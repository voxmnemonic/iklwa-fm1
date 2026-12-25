/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * IKLwA: the synth engine. The sequencer, locks, LFOs, song
 * mode and dirt are CUdGEL's; the voices, the chorus and the TANK are its own.
 * Copyright (c) 2026 CUdGEL contributors.
 *
 * Fixed-point throughout: the FM-1's audio interrupt must not touch the FPU
 * (the stock DSP is integer-only, and float there hangs the device), so no
 * float or double appears anywhere in this file. Conventions:
 *   signals Q24 (1.0 = 1 << 24), envelopes/decays Q30, gains Q24 or Q16,
 *   phases uint32 (one turn = 2^32). tools/check_tables.py checks the tables. */
#include "vs_engine.h"

#define VS_INLINE static inline __attribute__((always_inline))
/* One shared copy in RAM instead of an inlined copy at every call site:
 * keeps the image inside the FM-1's flash layout. */
#define VS_SHARED static VS_AUDIO_CODE __attribute__((noinline))
/* Control-only code (never runs in the audio interrupt): built for size.
 * clang's minsize is -Oz for one function; the audio path stays at -O2. */
#if defined(__clang__)
#define VS_CTRL __attribute__((minsize))
#else
#define VS_CTRL
#endif
/* Audio-context code that runs rarely (once per step or per hit, or on STOP):
 * kept in RAM like the rest of the audio path, but built for size. */
#define VS_RARE VS_SHARED VS_CTRL
#if defined(__clang__)
#define VS_NO_UNROLL _Pragma("clang loop unroll(disable)")
#else
#define VS_NO_UNROLL
#endif

#define Q24 (1 << 24)
#define Q30 (1 << 30)
/* a * b >> s, both operands 32-bit (every caller's operands fit int32).
 * The empty asm makes each operand a fresh 32-bit value where the multiply
 * happens. Without it JieLi's compiler (LLVM 4) hoists a loop-invariant
 * operand out of the loop already widened to 64 bits, and then multiplies
 * 64 x 64 (four multiplies and three adds) instead of 32 x 32 (one). */
#define VS_REG(x) __asm__("" : "+r"(x))
static inline __attribute__((always_inline)) int32_t mulq(int32_t a, int32_t b, unsigned s)
{
    VS_REG(a); VS_REG(b);
    return (int32_t)(((int64_t)a * b) >> s);
}
/* Clear a buffer, in the audio path: the empty asm keeps the compiler from
 * turning the loop into memset(), whose code is in flash. */
VS_INLINE void zero32(int32_t *p, unsigned n) { for (unsigned i = 0; i < n; ++i) { p[i] = 0; __asm__ volatile("" ::: "memory"); } }
VS_INLINE void zero16(int16_t *p, unsigned n) { for (unsigned i = 0; i < n; ++i) { p[i] = 0; __asm__ volatile("" ::: "memory"); } }
VS_INLINE int32_t copy32(void *to, const void *from, unsigned bytes)   /* 0: it was the same already */
{
    int32_t *d = (int32_t *)to, x = 0; const int32_t *s = (const int32_t *)from;
    for (unsigned i = 0; i < bytes / 4u; ++i) { x |= d[i] ^ s[i]; d[i] = s[i]; __asm__ volatile("" ::: "memory"); }
    return x;
}
#define MULQ(a, b, s) mulq((int32_t)(a), (int32_t)(b), (s))
#define K_Q24(x) ((int32_t)((x) * 16777216.0 + 0.5))     /* constant folding only */
#define K_Q30(x) ((int32_t)((x) * 1073741824.0 + 0.5))

/* ------------------------------------------------------------------ */
/* Integer waveshapes                                                  */
/* ------------------------------------------------------------------ */
/* The sine turn (1024 steps and the first again), the soft-clip and the
 * square-root curves: worked out at boot into RAM, in integers, giving
 * exactly the values tools/check_tables.py checks. RAM is cheaper than flash
 * here (2.5 KB less flash), and the audio code needs no quadrant logic. */
static int16_t tab_sin_q15[1025];
static int32_t tab_soft_q24[258];   /* soft(x), x in [0, 4], 256 steps (+1 guard) */
static int32_t tab_sqrt_q24[258];   /* sqrt(x), x in [0, 1], 256 steps (+1 guard) */
VS_CTRL static void sin_unfold(void)
{
    int64_t c = 1 << 30, sn = 0;               /* a turn of 1024 steps, rotated in Q30 */
    for (unsigned i = 0; i <= 256u; ++i) {
        int16_t v = (int16_t)((sn * 32767 + (1 << 29)) >> 30);
        int64_t c1 = (c * 1073721611 - sn * 6588356 + (1 << 29)) >> 30;
        sn = (sn * 1073721611 + c * 6588356 + (1 << 29)) >> 30; c = c1;
        tab_sin_q15[i] = v; tab_sin_q15[512u - i] = v;
        tab_sin_q15[512u + i] = (int16_t)-v; tab_sin_q15[(1024u - i)] = (int16_t)-v;
    }
    for (uint32_t i = 0; i < 258u; ++i) {
        /* soft(x) = x (27 + x^2) / (27 + 9 x^2), x = i / 64, rounded; 1 from x = 3 */
        uint64_t den = 110592u + 9u * i * i, num = ((uint64_t)(i * (110592u + i * i)) << 19) + den;
        tab_soft_q24[i] = i >= 192u ? Q24 : (int32_t)(num / (2u * den));
        /* round(sqrt(i << 40)): Newton from above, then round to nearest */
        uint64_t n = (uint64_t)i << 40, x = 1u << 25, y;
        while (n && (y = (x + n / x) >> 1) < x) x = y;
        if (!n) x = 0;
        tab_sqrt_q24[i] = (int32_t)(x + (n - x * x > x));
    }
}
/* sin, Q24: 1024 steps per turn, linear interpolation between them */
VS_INLINE int32_t lut_sin(uint32_t phase)             /* Q24 */
{
    uint32_t i = phase >> 22, f = (phase >> 6) & 0xffffu;
    int32_t a = tab_sin_q15[i], b = tab_sin_q15[i + 1u];
    return (a + (((b - a) * (int32_t)f) >> 16)) * 512;
}
VS_INLINE int32_t iabs(int32_t x) { return x < 0 ? -x : x; }
VS_INLINE int32_t clampi32(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : (x > hi ? hi : x); }
/* Shift toward zero. A plain >> rounds toward minus infinity, so in a
 * feedback loop the smallest negative values never decay: the reverb kept
 * ringing at about -44 dB forever. Rounding toward zero always loses energy. */
VS_INLINE int32_t shr_tz(int32_t x, unsigned s) { return x < 0 ? -((-x) >> s) : x >> s; }
VS_INLINE int32_t soft_i(int32_t x)                   /* tanh-like, Q24 in/out */
{
    int32_t a = iabs(x);
    int32_t y;
    if (a >= (4 << 24)) y = tab_soft_q24[256];
    else {
        uint32_t i = (uint32_t)a >> 18; int32_t f = (int32_t)((uint32_t)a & 0x3ffffu);
        int32_t p = tab_soft_q24[i], q = tab_soft_q24[i + 1];
        y = p + MULQ(q - p, f, 18);
    }
    return x < 0 ? -y : y;
}
VS_SHARED int32_t soft(int32_t x) { return soft_i(x); }
VS_INLINE int32_t root(int32_t a)                     /* sqrt on 0..1, Q24 */
{
    if (a <= 0) return 0;
    if (a >= Q24) return Q24;
    uint32_t i = (uint32_t)a >> 16; int32_t f = (int32_t)((uint32_t)a & 0xffffu);
    int32_t p = tab_sqrt_q24[i], q = tab_sqrt_q24[i + 1];
    return p + MULQ(q - p, f, 16);
}

/* ------------------------------------------------------------------ */
/* Names                                                               */
/* ------------------------------------------------------------------ */
static const char *const ratio_text[16] = {
    "0.25", "0.5", "1.0", "1.41", "1.5", "2.0", "2.37", "2.76",
    "3.0", "3.5", "4.2", "5.19", "6.13", "7.0", "9.6", "11.3"
};
static const uint32_t tab_ratio_q16[16] = {
    16384, 32768, 65536, 92406, 98304, 131072, 155320, 180879, 196608, 229376, 275251, 340132,
    401736, 458752, 629146, 740557
};
static const char *const dist_text[VS_NDIST] = { "SOFT", "HARD", "FOLD", "RECT", "FUZZ", "RASP" };
static const char *const node_text[VS_NNODE] = { "CLEAN", "GRIT", "FOLD", "RUST" };
static const char *const from_text[VS_NDKFROM] = { "AUTO", "BEAT", "KICK", "SNAR", "BASS", "HATC", "HATO", "TOM", "2OSC", "STMP", "ANY" };
static const char *const rel_text[VS_DK_RELS] = { "1/32", "1/16", "1/16D", "1/8", "1/8D", "1/4", "1/4D", "1/2" };
static const uint8_t rel_32nds[VS_DK_RELS] = { 1, 2, 3, 4, 6, 8, 12, 16 };
static const char *const track_names[VS_TRACKS] = { "BASS", "LEAD", "DRONE" };
static const char *const param_names[VS_NPARAM] = {
    "WAVE", "TUNE", "NOISE", "GLIDE",
    "WAVE 2", "PITCH 2", "FINE 2", "LEVEL 2",
    "WAVE 3", "PITCH 3", "FINE 3", "LEVEL 3",
    "CUTOFF", "RES", "ENV AMT", "DUCK>CUT",
    "F.ATTACK", "F.DECAY", "F.SUSTAIN", "F.RELEASE",
    "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
    "DRIVE", "TYPE", "SHAPE", "BIAS",
    "CHORUS", "TANK", "DUCK", "ACCENT",
    "LEVEL", "PAN", "GATE", "LOW CUT"
};
static const char *const mparam_names[VS_NMPARAM] = {
    "RATE", "DEPTH", "WIDTH", "RETURN",
    "DENSE", "REGEN", "TIME", "TONE",
    "DRIVE", "NODE", "WANDER", "SINK",
    "FROM", "DEPTH", "RELEASE", "TANK",
    "TANK", "DIRT", "TONE", "OUT",
    "TEMPO", "SWING", "LENGTH", "PATTERN"
};
/* The DRONE's stacks: four layers, in semitones from the note */
static const int8_t shape_semi[VS_SHAPES][4] = {
    { 0, 0, 0, 0 }, { 0, 7, 12, 19 }, { 0, -12, 12, 24 }, { 0, 7, 12, 15 },
    { 0, 5, 7, 12 }, { 0, 1, 7, 13 }, { 0, 7, 10, 15 }, { 0, 6, 11, 13 } };
static const char *const shape_text[VS_SHAPES] = { "UNISON", "FIFTH", "OCTAVE", "MINOR", "SUS", "DREAD", "MIN 7", "CLUSTER" };

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */
/* One dirt stage: drive -> shaper(type, shape) with bias -> wet/dry. */
struct vs_dirt {
    int32_t drive_q16, bias, bias_off, shape, mix;   /* Q24 except drive */
    int32_t dz_t, dz_inv, fold_mul;                   /* shape-derived, Q24 */
    int type;
};

/* Derived per-track coefficients (integer, computed in the panel task). */
struct vs_coef {
    uint32_t freq_inc, key_mul;                                    /* the root; Q16 down to the project's key */
    uint32_t ratio_q16; int32_t index, fdbk;                       /* DRONE: Q24 turns */
    int wave[3];                                                   /* BASS: each oscillator's wave */
    uint32_t osc_mul[3]; int32_t osc_mix[3], noise;                /* the oscillators against the note, Q16; how loud, Q24 */
    int32_t pos, pos2, travel, s_env, s_dec; int path;             /* LEAD: table position Q16 (a wave = 1), OSC 2's lead on it, the scan */
    int32_t f0, f1, f2;                                            /* LEAD: the filter's input, band and low in its output, Q16 */
    int32_t glide;                                                 /* Q30: how much of the way is left after a run */
    int32_t a_inc, a_sus, f_inc, f_sus;                            /* Q30: attack per sample, sustain */
    int32_t a_dec, a_rel, f_dec, f_rel;                            /* Q30 per-sample decays */
    int32_t cut, f_amt, f_acc, dk_cut, res_k;                      /* cutoff index Q16, env depths, Q16 */
    int32_t accent, lowcut;                                        /* Q24; Q30 */
    struct vs_dirt d;
    int32_t cho, vrb, duck, level, pan_l, pan_r;                   /* Q24 */
    int gate;                                                      /* of a step, out of 256 */
    /* DRONE */
    uint32_t lay_mul[4], lay_unstack[4];                           /* each layer against the note, Q16; the same without its stack */
    uint32_t mot_inc[4], drift_inc[4];                             /* per sample */
    int32_t mot, drift, sway, breath, wide;                        /* Q24 */
};

struct vs_voice {
    uint32_t inc, target, ph[3], wander;                           /* pitch and phases */
    int32_t amp, fenv, senv;                                       /* Q30 */
    int32_t dc_x, dc_y, ic1, ic2;                                  /* Q24 */
    int32_t gain, cut_now;                                         /* Q24; Q16 */
    int32_t fbump;                                                 /* accent on the cutoff, Q16 */
    uint32_t drive_boost;                                          /* Q16 */
    int gate_left, astage, fstage;                        /* 0 off, 1 attack, 2 decay/sustain, 3 release */
    int ratchet_left, ratchet_every, ratchet_count, ratchet_vel, note;
    int live, midi;                                                /* a key holds it: the panel's, or this MIDI note + 1 */
    const struct vs_coef *vc;                                      /* the sound this note plays with */
    uint32_t rng;
    unsigned shape;                                                /* this note's stack (0: the track's) */
};
/* the DRONE's four layers: an FM pair each, and its own slow wandering */
struct vs_layer { uint32_t car, mod, mot, drift, inc; int32_t fb, gl, gr, idx; };
static struct vs_layer lay[4];
static int32_t dr_ic[2][2], dr_dcx[2], dr_dcy[2], dr_nz;            /* its second side's filter state, breath */
static int32_t ld_s[4], ld_g, ld_i;                                 /* BASS's ladder: four stages, and its coefficients now, Q24 */
/* LEAD: the table that is playing, worked out from its recipe when it is
 * picked: eight waves, each an odd half turn (the other half is its negative)
 * at five sizes: 64, 32, 16, 8 and 4 harmonics in 129, 129, 65, 33 and 17
 * points. High notes play the smaller ones, so they do not alias. Q14. */
#define WT_LEN 373
#define WT_SH(sz) ((sz) ? (sz) - 1 : 0)         /* 128 >> this: its points in half a turn */
static int16_t wt[2][VS_WAVES][WT_LEN];         /* the one playing, and the next pattern's */
static const uint16_t wt_at[5] VS_AUDIO_DATA = { 0, 129, 258, 323, 356 };
static int8_t wt_built[2] = { -1, -1 };          /* the table in each */
static volatile uint8_t wt_now, wt_next;
#define WT_TOP (((VS_WAVES - 1) << 16) - 1)
static int32_t bend_q16[VS_TRACKS]; static uint32_t bend_mul[VS_TRACKS];   /* the bends now: semitones, and as a factor, Q18 */
static volatile int8_t bend_hand[VS_TRACKS], bend_step[VS_TRACKS]; static volatile int16_t bend_midi[VS_TRACKS];
static int32_t scan_pos; static volatile int scan_path_now;         /* LEAD: where it reads, Q16; how far along its PATH, Q8 */
static volatile uint8_t scan_view;

static struct vs_state st;
static struct vs_coef coef[VS_TRACKS];
/* Parameter locks: the control loop computes the sound of the next locked
 * steps into a few shared buffers ahead of time; the step that matches plays
 * with it. Nothing is computed in the audio interrupt. */
#define LOCK_BUFS (2 * VS_TRACKS)                     /* each track: the step sounding, and the next */
static struct vs_coef lock_coef[LOCK_BUFS];
static volatile uint32_t lock_tick[VS_TRACKS];
static volatile int8_t lock_buf[VS_TRACKS] = { -1, -1, -1 };
static volatile uint8_t lock_pat[VS_TRACKS];
static const struct vs_coef *next_coef;               /* audio side: set just before voice_trigger */
static struct vs_voice voice[VS_TRACKS];

/* Master derived values */
static struct vs_master {
    uint32_t ch_rate, ch_width; int32_t ch_depth_q16, ch_ret;
    int32_t tk_len[8], tk_g[8];                       /* line lengths Q8 (half-rate samples), loop gains Q24 */
    int32_t tk_c, tk_s, tk_ap, tk_lp, tk_hp;          /* mixing angle, diffusion, tone */
    int32_t tk_drive, tk_make, tk_mod, tk_sink, tk_ret; int tk_node, tk_rise;
    uint32_t tk_lfo;
    int32_t dk_depth, dk_tank, dk_inc; int dk_from;
    struct vs_dirt d; uint32_t tone; int32_t out;
    uint32_t step_q8; int32_t swing_q16;
} m;

/* Every pattern has its own sound. The control loop works out the next one
 * ahead of time, like the locks, and the audio side takes it whole on the step
 * where the pattern changes. The control loop then moves the settings: the old
 * ones into their pattern's kit, the new ones out of theirs. */
static struct vs_coef next_coefs[VS_TRACKS]; static struct vs_master next_m;
static volatile uint8_t kit_ready = 0xff;             /* the pattern those two are for; 0xff: none yet */
static volatile uint8_t kit_now;                      /* the pattern whose sound plays */
static uint8_t kit_live;                              /* control loop: the pattern whose settings st holds */

/* Event rings: one per producer (panel task, MIDI task). note < 16: a scale
 * step; 0x80 | n: MIDI note n, vel 0 its note off. */
struct vs_ring { volatile uint8_t head, tail; uint8_t track[64], vel[64], note[64]; };
static struct vs_ring ring_ui, ring_midi;
static volatile int run_request = -1;
static volatile unsigned perf_mask, link_mask;
static volatile uint8_t pattern_pending = 0xff;
static volatile uint8_t song_pos, song_bar, song_from;   /* song: entry playing, bars into it, PLAY start */
static volatile uint8_t flash_busy;
static volatile int8_t curve_target = -2;

/* Sequencer state (audio context) */
static int running;
static uint32_t tick;                 /* 16th-note counter since start */
static int countdown;                 /* samples to next tick */
static int current_step_len = 5000;
static volatile uint8_t pos_view[VS_TRACKS];
static volatile uint32_t skip_tick[VS_TRACKS];
static volatile uint8_t skip_valid[VS_TRACKS];

/* CHORUS: three taps a third of a turn apart */
#define CHO_SIZE 1024u
static int16_t cho_buf[CHO_SIZE];       /* Q13 */ static unsigned cho_w; static uint32_t cho_lfo;

/* The TANK: eight delay lines, all tuned from one TIME, mixed into each other
 * by plane rotations whose angle is DENSE, with REGEN allowed past 100% and
 * the overdrive inside the loop. The design is MAW's, from Vox's Katabasis
 * plugin, in fixed point at half the sample rate. */
#define TK_LINES 8
#ifndef TK_SIZE
#define TK_SIZE 2304u                   /* 104 ms at 22.05 kHz */
#endif
static int16_t tk_buf[TK_LINES][TK_SIZE];   /* Q13: +-4 */
static unsigned tk_w;
static int32_t tk_cur[TK_LINES];            /* read distance now, Q8 */
static int32_t tk_lp_s[TK_LINES], tk_hp_s[TK_LINES], tk_dc[TK_LINES], tk_gn[TK_LINES];
static int32_t tk_out;                      /* the return, gliding */
static int32_t tk_env, tk_lim = Q24; static uint32_t tk_lfo_ph;
static const uint16_t tk_ap_len[3] VS_AUDIO_DATA = { 281, 199, 104 };
static int16_t tk_ap_buf[3][284]; /* Q13 */ static unsigned tk_ap_i[3];
#define SH_SIZE 1024u                       /* the octave shifter that makes it SINK (or rise) */
static int16_t sh_buf[SH_SIZE]; static unsigned sh_w; static uint32_t sh_ph; static int32_t sh_lp, sh_amt, sh_hp;
static int tk_phase; static int32_t tk_in_g = Q24;
static int32_t tk_dn[10], tk_ul[5], tk_ur[5];   /* the last samples in, and out of each side */

/* DUCK: a hit pushes the envelope to its velocity, RELEASE lets it back */
static volatile uint8_t dk_cnt[8], dk_vel[8]; static uint8_t dk_was[8];
static int32_t dk_lvl, dk_ph, dk_s, dk_e;   /* Q24: now, at the run's start and end */
static volatile uint8_t dk_view; static volatile uint16_t dk_lane;
static volatile uint8_t link_seq; static uint8_t link_seen_seq;
static uint32_t link_idle = 1u << 30, kick_idle = 1u << 30;

/* Idle tracking: an effect is skipped once its input is silent and its tail
 * has died away, so a quiet machine costs ~nothing. */
#define QUIET (Q24 >> 14)                         /* about -84 dB */
static int tail_cap; static int32_t drown;           /* STOP holds REGEN under 100%; how far DROWN has gone */
static uint32_t shape_ram[VS_SHAPES][4];              /* the stacks as pitch, Q16, in RAM for the audio side */
static int fx_cho_left, fx_tk_left, master_left;
static int32_t master_lp_l, master_lp_r, mdc_xl, mdc_yl, mdc_xr, mdc_yr;

static volatile uint8_t activity[VS_TRACKS];
static volatile uint8_t hit_count[VS_TRACKS];   /* +1 per trigger: the UI flashes on a change */
static volatile uint8_t peak_view, tank_view; static int32_t peak_hold, tank_hold;

/* ------------------------------------------------------------------ */
/* Dirt                                                                */
/* ------------------------------------------------------------------ */
VS_INLINE int32_t deadzone(int32_t x, int32_t t, int32_t inv)
{
    int32_t a = iabs(x);
    if (a <= t) return 0;
    a = MULQ(a - t, inv, 24);
    return x < 0 ? -a : a;
}
/* x already driven and biased (Q24, |x| <= 30); SHAPE per type:
 *   SOFT knee (round -> brick)   HARD crossover dead zone
 *   FOLD number of folds         RECT half-wave -> full-wave
 *   FUZZ sputter gate            RASP square root -> fourth root
 * if-chain rather than switch: no jump table in Flash-resident rodata. */
VS_CTRL static __attribute__((noinline)) int32_t shaper(int32_t x, const struct vs_dirt *d)   /* control side: curves, bias offset */
{
    int type = d->type; int32_t s = d->shape;
    if (type == VS_D_SOFT) {
        int32_t a = soft(x);
        return s ? a + MULQ(clampi32(x, -Q24, Q24) - a, s, 24) : a;   /* SHAPE 0: plain soft clip */
    }
    if (type == VS_D_HARD) return clampi32(deadzone(x, d->dz_t, d->dz_inv), -Q24, Q24);
    if (type == VS_D_FOLD) {
        int32_t u = MULQ(x, d->fold_mul, 24) + Q24;     /* (x * folds + 1) */
        int32_t y = (u >> 2) & (Q24 - 1);                /* fractional part of u / 4 */
        return y < (Q24 >> 1) ? 4 * y - Q24 : 3 * Q24 - 4 * y;
    }
    if (type == VS_D_RECT) {
        int32_t h = x > 0 ? x : 0;
        return soft(2 * (s ? h + MULQ(iabs(x) - h, s, 24) : h));
    }
    if (type == VS_D_FUZZ) {
        int32_t y = deadzone(x, d->dz_t, d->dz_inv);
        y = y > 0 ? MULQ(y, K_Q24(2.5), 24) : MULQ(y, K_Q24(0.6), 24);
        return clampi32(MULQ(soft(y), K_Q24(1.3), 24), -K_Q24(0.7), Q24);
    }
    int32_t a = iabs(x); if (a > Q24) a = Q24;
    int32_t r = root(a);
    if (s) r = r + MULQ(root(r) - r, s, 24);
    return x < 0 ? -r : r;
}
VS_INLINE int32_t dirt_static(const struct vs_dirt *d, int32_t x, uint32_t boost_q16)
{
    int64_t g = ((int64_t)d->drive_q16 * boost_q16) >> 16;
    int64_t driven = ((int64_t)x * g) >> 16;
    if (driven > (30 << 24)) driven = 30 << 24;
    if (driven < -(30 << 24)) driven = -(30 << 24);
    int32_t wet = shaper((int32_t)driven + d->bias, d) - d->bias_off;
    return x + MULQ(wet - x, d->mix, 24);
}
/* A dirt stage over a run of samples, in place: the same math as dirt_static
 * per sample, with the TYPE chosen once for the run instead of per sample,
 * and no function call per sample. */
#define DIRT_LOOP(SHAPE) \
    for (unsigned k = 0; k < n; ++k) { \
        int32_t x = buf[k]; \
        int32_t u = MULQ(clampi32(x, -xmax, xmax), dgain, 16) + bias, wet; \
        SHAPE; \
        wet -= bias_off; \
        buf[k] = mix == Q24 ? wet : x + MULQ(wet - x, mix, 24); \
    }
VS_SHARED void dirt_run(const struct vs_dirt *d, int32_t *buf, unsigned n, int32_t dgain)
{
    const int32_t bias = d->bias, bias_off = d->bias_off, mix = d->mix, s = d->shape;
    const int32_t dz_t = d->dz_t, dz_inv = d->dz_inv, fold_mul = d->fold_mul;
    /* the drive stops at 30.0: clamping the input instead keeps it in 32 bits */
    /* (30 << 40) / dgain, rounded down a little, in 32-bit math */
    const uint32_t lim = (30u << 24) / (((uint32_t)dgain >> 8) + 1u);
    const int32_t xmax = lim > (0x7fffffffu >> 8) ? 0x7fffffff : (int32_t)(lim << 8);
    switch (d->type) {
    case VS_D_SOFT:
        if (!s) { DIRT_LOOP(wet = soft_i(u)) }
        else { DIRT_LOOP(wet = soft_i(u); wet += MULQ(clampi32(u, -Q24, Q24) - wet, s, 24)) }
        break;
    case VS_D_HARD:
        DIRT_LOOP(wet = clampi32(deadzone(u, dz_t, dz_inv), -Q24, Q24))
        break;
    case VS_D_FOLD:
        DIRT_LOOP(int32_t f = ((MULQ(u, fold_mul, 24) + Q24) >> 2) & (Q24 - 1);
                  wet = f < (Q24 >> 1) ? 4 * f - Q24 : 3 * Q24 - 4 * f)
        break;
    case VS_D_RECT:
        DIRT_LOOP(int32_t h = u > 0 ? u : 0;
                  wet = soft_i(2 * (s ? h + MULQ(iabs(u) - h, s, 24) : h)))
        break;
    case VS_D_FUZZ:
        DIRT_LOOP(int32_t y = deadzone(u, dz_t, dz_inv);
                  y = y > 0 ? MULQ(y, K_Q24(2.5), 24) : MULQ(y, K_Q24(0.6), 24);
                  wet = clampi32(MULQ(soft_i(y), K_Q24(1.3), 24), -K_Q24(0.7), Q24))
        break;
    default:   /* RASP */
        DIRT_LOOP(int32_t a = iabs(u); if (a > Q24) a = Q24;
                  int32_t r = root(a);
                  if (s) r = r + MULQ(root(r) - r, s, 24);
                  wet = u < 0 ? -r : r)
        break;
    }
}
#undef DIRT_LOOP
VS_CTRL static __attribute__((noinline)) void dirt_setup(struct vs_dirt *d, int drive, int type, int shape, int bias, int mix, int max_gain)
{
    d->drive_q16 = 65536 + (int32_t)((int64_t)drive * drive * max_gain * 65536 / 16129);
    d->type = (type * VS_NDIST) >> 7;
    d->shape = shape * 132104;
    d->bias = (bias - 64) * 209715;                      /* +-0.8 */
    d->mix = mix >= 127 ? Q24 : mix * 132104;
    int32_t t = 0;
    if (d->type == VS_D_HARD) t = MULQ(d->shape, K_Q24(0.4), 24);
    if (d->type == VS_D_FUZZ) t = MULQ(d->shape, K_Q24(0.3), 24);
    d->dz_t = t;
    d->dz_inv = (int32_t)(((int64_t)1 << 48) / (Q24 - t + 17));
    d->fold_mul = Q24 + 3 * d->shape;
    d->bias_off = shaper(d->bias, d);
}

/* ------------------------------------------------------------------ */
/* Parameter mapping (panel task, integers only)                       */
/* ------------------------------------------------------------------ */
/* TUNE: semitones from E0 (20.6 Hz), 0..84; step notes: a minor scale above it */
static const uint16_t semi_q15[12] VS_AUDIO_DATA = {   /* the audio side plays MIDI notes with it */
    32768, 34716, 36781, 38968, 41285, 43740, 46341, 49097, 52016, 55109, 58386, 61858 };
VS_CTRL static int tune_semi(int v) { return (v * 84 + 63) / 127; }
/* The step notes' scale, kept in the unused GLOBAL "pattern"
 * byte of the master parameters: 0 = natural minor, as before. */
#define VS_NSCALES 9
static const uint16_t scale_mask[VS_NSCALES] = {     /* bit n: semitone n above the root */
    0x5ad, 0x5ab, 0x56b, 0x6ad, 0x9ad, 0x5b3, 0xab5, 0x4a9, 0xfff };
static const char *const scale_names[VS_NSCALES] = {
    "MINOR", "PHRYGIAN", "LOCRIAN", "DORIAN", "HARM MIN", "PHRYG DOM", "MAJOR", "MIN PENTA", "CHROMATIC" };
static uint8_t scale_now[16];                        /* semitones of the 16 step notes */
static uint32_t scale_mul[16];                       /* their pitch, Q16 (in RAM for the audio side) */
VS_CTRL static void scale_build(void)
{
    unsigned m = scale_mask[st.mparam[VS_M_PATTERN] < VS_NSCALES ? st.mparam[VS_M_PATTERN] : 0], s = 0;
    for (unsigned i = 0; i < 16; ++i, ++s) {
        while (!(m >> (s % 12) & 1u)) ++s;
        scale_now[i] = (uint8_t)s;
        scale_mul[i] = ((uint32_t)semi_q15[s % 12] * 2u) << (s / 12);
    }
}
/* The project's key : kept in the
 * unused GLOBAL "length" byte, 0-11 = C-B, anything else = each track's own
 * TUNE. A melodic track's root drops to the key's note at or below its TUNE. */
VS_CTRL static int key_shift(int tune, unsigned t)
{
    unsigned k = st.mparam[VS_M_LENGTH];
    (void)t; if (k >= 12) return 0;
    int off = (int)((tune_semi(tune) + 4 + 12 - k) % 12);    /* semitones down... */
    return off > tune_semi(tune) ? off - 12 : off;            /* ...or up, at the very bottom */
}
static void recompute_track(unsigned t);
VS_CTRL unsigned vs_key_step(int d)
{
    unsigned k = st.mparam[VS_M_LENGTH] < 12 ? st.mparam[VS_M_LENGTH] : 12;
    if (d) { k = (k + (d > 0 ? 1u : 12u)) % 13u; st.mparam[VS_M_LENGTH] = (uint8_t)k; for (unsigned t = 0; t < VS_TRACKS; ++t) recompute_track(t); }
    return k;
}
/* TUNE up or down an octave (12 semitones) */
VS_CTRL void vs_octave(unsigned t, int d)
{
    int s = tune_semi(st.param[t][VS_TUNE]) + (d > 0 ? 12 : -12), v = 0;
    if (s < 0 || s > 84) return;
    while (tune_semi(v) < s) ++v;
    vs_param_set(t, VS_TUNE, v);
}
VS_CTRL unsigned vs_scale_step(int d)
{
    int sc = st.mparam[VS_M_PATTERN] < VS_NSCALES ? st.mparam[VS_M_PATTERN] : 0;
    if (d) { sc = (sc + (d > 0 ? 1 : -1) + VS_NSCALES) % VS_NSCALES; st.mparam[VS_M_PATTERN] = (uint8_t)sc; scale_build(); }
    return (unsigned)sc;
}
VS_CTRL const char *vs_scale_name(unsigned sc) { return scale_names[sc < VS_NSCALES ? sc : 0]; }
#define STEP_SEMIS scale_now
#define STEP_MUL scale_mul

/* base * 2^(oct / 4096 * v / 127), linear between the semitones of semi_q15 */
VS_CTRL static __attribute__((noinline)) int32_t exp_up(int v, int32_t base, int oct)
{
    int e = v * oct / 127, n = (e & 4095) * 12, i = n >> 12;
    int lo = semi_q15[i], hi = i < 11 ? semi_q15[i + 1] : 65536;
    return (int32_t)((((int64_t)base << (e >> 12)) * (lo + ((hi - lo) * (n & 4095) >> 12)) + (1 << 14)) >> 15);
}
/* e^-x, Q30, for x in Q30 up to 3 */
VS_CTRL static __attribute__((noinline)) int32_t exp_neg(uint32_t x)
{
    int32_t y = (int32_t)(x >> 6), r = Q30 - y + (int32_t)(((int64_t)y * y) >> 31);
    for (int i = 0; i < 6; ++i) r = MULQ(r, r, 30);
    return r;
}
#define decay_q30(v) exp_neg((uint32_t)exp_up(127 - (v), 41062, 11 * 4096))      /* to 1/1000 in 2 ms to 4 s */
#define tone_q30(v) ((v) >= 127 ? Q30 : Q30 - exp_neg((uint32_t)exp_up(v, 22947500, 29082)))   /* 150 Hz to 20 kHz */
#define chorus_inc(v) ((uint32_t)exp_up(v, 4870, 27033))                          /* 0.05 to 4.85 Hz */
/* attack: 0 = at once, else up to 4 s, linear */
VS_CTRL static int32_t syn_attack(int v) { return v ? (int32_t)(Q30 / (1 + v * v * 176400 / 16129)) : Q30; }
VS_CTRL static uint32_t semi_mul(int s)               /* 2^(s/12), Q16, s -36..60 */
{
    s += 36;
    return ((uint32_t)semi_q15[s % 12] * 2u << (s / 12)) >> 3;
}
/* tan(pi f / rate), Q16, for the cutoff: every 4th step of 150 Hz to 20.5 kHz. In RAM for the audio side */
static const uint32_t syn_g[34] VS_AUDIO_DATA = {
    700, 818, 955, 1115, 1302, 1520, 1775, 2073, 2421, 2828, 3302, 3857,
    4506, 5264, 6152, 7191, 8409, 9838, 11519, 13500, 15844, 18632, 21967, 25998,
    30931, 37081, 44954, 55429, 70199, 93049, 134591, 240780, 413778, 413778
};

/* ---- LEAD's wavetables ----
 * Every wave is made of sines that start together, so each is odd and neighbours
 * melt into each other without cancelling. A recipe gives the 64 harmonics of
 * wave u of 8, or half a turn drawn in time and then taken apart into them. */
enum { WT_SAW, WT_SQUARE, WT_PULSE, WT_SYNC, WT_FOLD, WT_FM, WT_VOWEL, WT_ORGAN, WT_BELL, WT_GLITCH };
static const char *const table_text[VS_TABLES] = { "SAW", "SQUARE", "PULSE", "SYNC", "FOLD", "FM", "VOWEL", "ORGAN", "BELL", "GLITCH" };
static const uint8_t vowel[VS_WAVES] = { 0x25, 0x35, 0x46, 0x47, 0x49, 0x3b, 0x2d, 0x2f };   /* U O A E I: two peaks, as harmonics */
static const uint8_t drawbar[9] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
VS_CTRL static int32_t wt_sum(const int32_t *a, int nh, int i, int sh)   /* point i of 128 >> sh in half a turn */
{
    int64_t s = 0;
    for (int h = 1; h <= nh; ++h) s += (int64_t)a[h] * tab_sin_q15[(unsigned)(h * i) << (sh + 2) & 1023u];
    return (int32_t)(s >> 15);
}
VS_CTRL static __attribute__((noinline)) void wt_build(unsigned b, int type)
{
    uint32_t rng = 0x6d2b79f5u;
    wt_built[b] = (int8_t)type;
    for (int u = 0; u < VS_WAVES; ++u) {
        int32_t a[65];                                      /* the harmonics, Q12 */
        for (int h = 1; h <= 64; ++h) {
            int32_t v = 0; const int one = 4096 / h;
            if (type <= WT_SQUARE) v = type == WT_SQUARE && !(h & 1) ? 0 : (one << 2 * u) / ((1 << 2 * u) + h * h);   /* a sine opens up */
            else if (type == WT_PULSE) v = iabs(lut_sin((uint32_t)h * (uint32_t)(VS_WAVES - u) << 27) >> 12) / h;     /* thinner and thinner */
            else if (type == WT_VOWEL) { int p = h - (vowel[u] >> 4), q = h - (vowel[u] & 15); v = 4096 / (1 + 2 * p * p) + 3000 / (1 + 2 * q * q) + 600 / h; }
            else if (type == WT_ORGAN) { for (int k = 0; k < u + 2; ++k) if (drawbar[k] == h) v = 4096 - k * 300; }
            else if (type == WT_BELL) v = h == 1 ? 4096 : h == 3 + u ? 3000 : h == 7 + 2 * u ? 2200 : h == 12 + 5 * u ? 1500 : 0;
            else if (type == WT_GLITCH) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; v = h == 1 ? 3000 : (rng & 0x3000u) ? 0 : (int)(rng >> 20) * 3 / (h + 2); }
            a[h] = v;
        }
        if (type >= WT_SYNC && type <= WT_FM) {
            for (int i = 1; i < 128; ++i) {
                const uint32_t th = (uint32_t)i << 24; const int32_t s = lut_sin(th);
                int32_t x;
                if (type == WT_SYNC) x = MULQ(lut_sin((th >> 2) * (uint32_t)(4 + 5 * u)), (Q24 + lut_sin(th + (1u << 30))) >> 1, 24);   /* a faster sine, cut off */
                else x = lut_sin((type == WT_FM ? th : 0) + (uint32_t)(s >> 4) * (uint32_t)(type == WT_FM ? 370 * u : 820 + 530 * u));
                x >>= 12;
                for (int h = 1; h <= 64; ++h) a[h] += (x * tab_sin_q15[(unsigned)(h * i) << 2 & 1023u]) >> 9;
            }
            for (int h = 1; h <= 64; ++h) a[h] >>= 12;
        }
        int32_t peak = 1, n = 0; uint32_t e = 0;            /* equally loud, inside the numbers */
        for (int i = 0; i < 128; ++i) { int32_t x = iabs(wt_sum(a, 64, i, 0)); if (x > peak) peak = x; e += (uint32_t)(x * x) >> 7; }
        while ((uint32_t)((n + 1) * (n + 1)) <= e) ++n;
        int32_t g = (7400 << 12) / (n + 1), top = (32000 << 12) / peak;
        if (g > top) g = top;
        int16_t *o = wt[b][u];
        for (int sz = 0; sz < 5; ++sz)
            for (int i = 0; i <= 128 >> WT_SH(sz); ++i) *o++ = (int16_t)clampi32((int32_t)(((int64_t)wt_sum(a, 64 >> sz, i, WT_SH(sz)) * g) >> 12), -32767, 32767);
    }
}

VS_CTRL static void copy(void *d, const void *s, unsigned n) { while (n--) ((uint8_t *)d)[n] = ((const uint8_t *)s)[n]; }

/* How far along its PATH a step of LEAD is, Q8: RISE, BOUNCE, BEAT, ZIGZAG, RANDOM */
VS_RARE int path_at(int path, unsigned s, unsigned len)
{
    if (path == 1) { s *= 2; if (s >= len) s = 2 * len - s; }          /* there and back */
    if (path == 2) { s &= 3u; len = 4; }                               /* once a beat */
    if (path == 3) return s & 1u ? 256 : 0;
    if (path == 4) { s = (s + 7u) * 2654435761u; return (int)((s ^ s >> 15) & 255u); }
    if (path != 1) --len;
    return len ? (int)(s * 256u / len) : 0;
}

VS_CTRL static __attribute__((noinline)) void compute_coef(struct vs_coef *c, const uint8_t *p, unsigned t)
{
    {   int sm = tune_semi(p[VS_TUNE]), ks = key_shift(p[VS_TUNE], t);
        c->freq_inc = (uint32_t)(((uint64_t)(2006434u << (sm / 12)) * semi_q15[sm % 12]) >> 15);
        c->key_mul = semi_mul(-ks); }
    {   int g = p[VS_GLIDE];                               /* 0 = at once, 127 = about a second */
        c->glide = g ? (int32_t)(Q30 - (int32_t)((uint32_t)Q30 / (2u + (unsigned)(g * g) / 32u))) : 0; }
    for (unsigned k = 0; k < 2; ++k) {                     /* the second and third oscillators: PITCH, FINE, LEVEL */
        const uint8_t *q = p + (k ? VS_X1 : VS_RATIO);
        c->osc_mul[k + 1] = (uint32_t)(((uint64_t)semi_mul(((q[1] * 49) >> 7) - 24) * (uint32_t)(65536 + (q[2] - 64) * 30)) >> 16);
        c->osc_mix[k + 1] = q[3] * 132104; c->wave[k + 1] = (q[0] * VS_VCOS) >> 7;
    }
    c->a_inc = syn_attack(p[VS_ATK]); c->a_dec = decay_q30(p[VS_DECAY]);
    c->a_sus = p[VS_SUS] * 8454660; c->a_rel = decay_q30(p[VS_REL]);
    c->f_inc = syn_attack(p[VS_FATK]); c->f_dec = decay_q30(p[VS_FDEC]);
    c->f_sus = p[VS_FSUS] * 8454660; c->f_rel = decay_q30(p[VS_FREL]);
    c->cut = p[VS_CUT] << 16;
    c->f_amt = (p[VS_ENVAMT] - 64) * 131072;              /* +-126 steps of cutoff */
    c->f_acc = t == VS_BASS_T ? p[VS_ACCENT] << 14 : 1 << 20;   /* an accent opens it */
    c->dk_cut = p[VS_DUCKCUT] * 49152;                    /* the duck shuts it by up to 95 steps */
    c->res_k = 131072 - p[VS_RES] * 127140 / 127;
    c->accent = p[VS_ACCENT] * 132104;
    c->lowcut = K_Q30(0.0014) + p[VS_VEL] * p[VS_VEL] * 5000;      /* the DC blocker, up to ~500 Hz */
    c->cho = p[VS_CHO] * 132104;
    c->vrb = p[VS_VRB] * p[VS_VRB] * 1040;
    c->duck = p[VS_DUCK] * 132104;
    c->level = p[VS_LEVEL] * p[VS_LEVEL] * 1040;
    uint32_t ph = (uint32_t)p[VS_PAN] * 8454660u;           /* 0..quarter turn */
    c->pan_r = lut_sin(ph);
    c->pan_l = lut_sin(ph + 1073741824u);
    c->gate = 12 + p[VS_GATE] * 244 / 127;
    dirt_setup(&c->d, p[VS_DRIVE], p[VS_DTYPE], p[VS_SHAPE], p[VS_BIAS], 127, 60);
    if (t == VS_BASS_T) {
        c->wave[0] = (p[VS_WAVE] * VS_VCOS) >> 7;
        c->noise = p[VS_SUB] * p[VS_SUB] * 1040;
        c->res_k = p[VS_RES] * 2200;                          /* the ladder's feedback: it sings by itself from about 4 */
    } else if (t == VS_LEAD_T) {
        static const int8_t mix[VS_FTYPES][3] = { { 0, 0, 1 }, { 0, 1, 0 }, { 1, -1, -1 }, { 1, -1, 0 }, { -1, 1, 2 } };
        const int8_t *f = mix[(p[VS_DUCKCUT] * VS_FTYPES) >> 7];
        c->f0 = f[0] * 65536; c->f1 = f[1] * c->res_k; c->f2 = f[2] * 65536;   /* the band at the same height whatever RES */
        c->dk_cut = 0;
        c->pos = p[VS_SUB] * WT_TOP / 127;
        c->pos2 = (p[VS_X1] - 64) * 7168;
        c->path = (p[VS_RATIO] * VS_PATHS) >> 7;
        c->travel = (p[VS_INDEX] - 64) * 7282;
        c->s_env = (p[VS_FMDEC] - 64) * 7282; c->s_dec = decay_q30(p[VS_FDBK]);
    } else {
        static const uint16_t wob[4] = { 256, 197, 335, 151 };   /* the layers never line up again */
        unsigned sh = (p[VS_WAVE] * VS_SHAPES) >> 7;
        for (unsigned k = 0; k < 4; ++k) {
            /* SPREAD also sets the layers a few cents apart */
            int32_t cents = (int32_t)(((int)k * 2 - 3) * (int)p[VS_SUB]) / 40;
            c->lay_mul[k] = (uint32_t)((int64_t)semi_mul(shape_semi[sh][k]) * (65536 + cents * 38) >> 16);
            c->lay_unstack[k] = (uint32_t)((((uint64_t)1 << 32) / semi_mul(shape_semi[sh][k])));
            uint32_t r = chorus_inc(p[VS_X1]) >> 2;            /* MOTION: 0.012 to 1.2 Hz */
            c->mot_inc[k] = (uint32_t)(((uint64_t)r * wob[k]) >> 8);
            c->drift_inc[k] = 9000u + 3100u * k;                  /* DRIFT: 0.09 to 0.19 Hz */
        }
        c->ratio_q16 = tab_ratio_q16[p[VS_RATIO] >> 3];
        c->index = p[VS_INDEX] * p[VS_INDEX] * 900; c->s_dec = decay_q30(p[VS_FMDEC]);
        c->fdbk = p[VS_FDBK] * 26000;
        c->drift = p[VS_FMDEC] * p[VS_FMDEC] * 1040;
        c->wide = p[VS_SUB] * 132104;
        c->mot = p[VS_X2] * 132104;
        c->breath = p[VS_X3] * p[VS_X3] * 700;
        c->sway = p[VS_X4] * 132104;
    }
}

/* LEAD's table for the sound playing, or the next one: they share it if they can */
VS_CTRL static void wt_pick(int next, const uint8_t *p)
{
    const int w = (p[VS_WAVE] * VS_TABLES) >> 7; unsigned b = wt_now;
    if (next && wt_built[b] != w) b ^= 1u;
    if (wt_built[b] != w) { kit_ready = 0xff; wt_build(b, w); }
    if (next) wt_next = (uint8_t)b;
}

VS_CTRL static __attribute__((noinline)) void recompute_track(unsigned t)
{
    if (kit_live != kit_now) return;                        /* the pattern just changed: vs_lfo_tick sorts it out */
    if (t == VS_LEAD_T) wt_pick(0, st.param[t]);
    compute_coef(&coef[t], st.param[t], t); lock_buf[t] = -1;
}

/* ---- parameter locks (control context) ---- */
VS_CTRL int vs_lock_get(unsigned pat, unsigned s, unsigned t, unsigned p)
{
    const struct vs_lock *l = st.lock[pat % VS_PATTERNS];
    for (unsigned i = 0; i < VS_LOCKS; ++i)
        if (l[i].step == s && l[i].track == t && l[i].param == p) return l[i].value;
    return -1;
}

VS_CTRL int vs_lock_set(unsigned pat, unsigned s, unsigned t, unsigned p, int v)
{
    struct vs_lock *l = st.lock[pat % VS_PATTERNS], *free_slot = 0;
    v = v < 0 ? 0 : (v > 127 ? 127 : v);
    for (unsigned i = 0; i < VS_LOCKS; ++i) {
        if (l[i].step == s && l[i].track == t && l[i].param == p) { l[i].value = (uint8_t)v; lock_buf[t] = -1; return 0; }
        if (l[i].step == 0xff && !free_slot) free_slot = &l[i];
    }
    if (!free_slot) return -1;
    free_slot->track = (uint8_t)t; free_slot->param = (uint8_t)p; free_slot->value = (uint8_t)v;
    free_slot->step = (uint8_t)s;
    lock_buf[t] = -1;
    return 0;
}

VS_CTRL unsigned vs_lock_clear(unsigned pat, unsigned s, unsigned t)
{
    struct vs_lock *l = st.lock[pat % VS_PATTERNS];
    unsigned n = 0;
    for (unsigned i = 0; i < VS_LOCKS; ++i)
        if (l[i].step != 0xff && l[i].track == t && (s == 0xff || l[i].step == s)) { l[i].step = 0xff; ++n; }
    if (t < VS_TRACKS) lock_buf[t] = -1;
    return n;
}

#if !defined(__GCC_PI32V2__)   /* the host tests' */
VS_CTRL unsigned vs_lock_count(unsigned pat)
{
    unsigned n = 0;
    for (unsigned i = 0; i < VS_LOCKS; ++i) n += st.lock[pat % VS_PATTERNS][i].step != 0xff;
    return n;
}
#endif

/* The pattern the next bar plays, or with `far` the one after this, bars away or not */
VS_CTRL static unsigned pattern_after(int far)
{
    if (st.song_on && st.song_len) {                        /* the song may be about to move on */
        const unsigned sp = song_pos < st.song_len ? song_pos : 0;
        if (!running) return st.song[song_from < st.song_len ? song_from : 0].pattern;
        if ((tick && song_bar + 1u >= st.song[sp].bars) || (far && pattern_pending == 0xff)) return st.song[(sp + 1u) % st.song_len].pattern;
    }
    const unsigned q = pattern_pending;
    return q != 0xff ? q : st.current;
}

VS_CTRL void vs_locks_prepare(void)
{
    static unsigned rr;
    uint32_t T = running ? tick : 0;                        /* the next step to play */
    const unsigned pi = T & 15u ? st.current : pattern_after(0);
    const struct vs_pattern *p = &st.pattern[pi];
    const struct vs_lock *l = st.lock[pi];
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        if (lock_buf[t] >= 0 && lock_tick[t] == T && lock_pat[t] == pi) continue;   /* ready */
        unsigned len = p->length[t]; if (!len || len > VS_MAX_STEPS) len = 16;
        unsigned pos = (unsigned)(T % len);
        uint8_t pv[VS_NPARAM]; int any = 0;
        copy(pv, pi == kit_live ? st.param[t] : st.kit[pi].param[t], VS_NPARAM);
        for (unsigned i = 0; i < VS_LOCKS; ++i)
            if (l[i].step == pos && l[i].track == t && l[i].param < VS_NPARAM) { pv[l[i].param] = l[i].value; any = 1; }
        lock_buf[t] = -1;
        if (!any || !(p->steps[t][pos] & VS_STEP_ON)) continue;
        unsigned busy = 0;                                  /* buffers a note is sounding with, or another track waits on */
        for (unsigned u = 0; u < VS_TRACKS; ++u) {
            if (u != t && lock_buf[u] >= 0 && lock_tick[u] == T) busy |= 1u << lock_buf[u];
            for (unsigned k = 0; k < LOCK_BUFS; ++k) if (voice[u].vc == &lock_coef[k]) busy |= 1u << k;
        }
        int b = -1;
        for (unsigned k = 0; k < LOCK_BUFS && b < 0; ++k) { unsigned c = (rr + k) % LOCK_BUFS; if (!(busy >> c & 1u)) b = (int)c; }
        if (b < 0) continue;                                /* more locked tracks than buffers */
        rr = (unsigned)b + 1u;
        compute_coef(&lock_coef[b], pv, t);
        if (t == VS_LEAD_T && vs_lock_get(pi, pos, t, VS_SUB) >= 0) lock_coef[b].travel = 0;   /* POSITION locked: right there, off the path */
        lock_tick[t] = T; lock_pat[t] = (uint8_t)pi;
        lock_buf[t] = (int8_t)b;
    }
}

/* How far each line shrinks at full DENSE (Q8): distinct, so the echoes never
 * line up again */
static const uint8_t tk_spread[TK_LINES] = { 0, 157, 56, 117, 23, 179, 85, 138 };
/* REGEN: 0..112 is 0-100%, fine towards the top; past it the tail grows */
VS_CTRL static int32_t regen_q24(int v)
{
    if (v > 112) return Q24 + (v - 112) * 95000;            /* to 108% */
    int32_t u = (112 - v) * 149797;                          /* 1 at 0, 0 at 112 */
    return Q24 - MULQ(u, u, 24);
}
VS_CTRL static void recompute_master(struct vs_master *o, const uint8_t *p)
{
    o->ch_rate = chorus_inc(p[VS_M_CHRATE]);
    o->ch_depth_q16 = p[VS_M_CHDEPTH] * 170000;              /* 7.5 ms max, samples Q16 */
    o->ch_width = p[VS_M_CHWIDTH];
    o->ch_ret = p[VS_M_CHRET] * p[VS_M_CHRET] * 1300;
    /* the tank */
    {   int dense = p[VS_M_DENSE], v = p[VS_M_TIME];
        int32_t top = (int32_t)((TK_SIZE - 180u) << 8), len = (150 << 8) + (int32_t)((int64_t)(top - (150 << 8)) * v * v / 16129);
        int32_t g = regen_q24(p[VS_M_REGEN]);
        for (unsigned i = 0; i < TK_LINES; ++i) {
            int32_t shr = tk_spread[i] * dense / 127;         /* out of 256 */
            o->tk_len[i] = (len - (int32_t)(((int64_t)len * shr) >> 8)) & ~255;
            o->tk_g[i] = Q24 - (int32_t)(((int64_t)(Q24 - g) * (256 - shr)) >> 8);   /* they die together */
        }
        uint32_t th = (uint32_t)root(dense * 132104) * 32u;   /* to an eighth of a turn */
        o->tk_c = lut_sin(th + (1u << 30)); o->tk_s = lut_sin(th);
        o->tk_ap = MULQ(root(dense * 132104), K_Q24(0.62), 24);
    }
    {   int t = p[VS_M_TTONE] - 64;                         /* below 0 darker each pass, above thinner */
        o->tk_lp = t < 0 ? K_Q24(0.86) + t * 210000 : K_Q24(0.86);
        o->tk_hp = t > 0 ? t * t * 1100 : 0; }
    {   int d = p[VS_M_TDRIVE];
        o->tk_node = (p[VS_M_NODE] * VS_NNODE) >> 7;
        o->tk_drive = 65536 + d * d * 28;                    /* x1..x7.9, Q16 */
        o->tk_make = (int32_t)(((int64_t)Q24 << 16) / o->tk_drive); }
    o->tk_mod = p[VS_M_WANDER] * p[VS_M_WANDER] * 2;         /* up to 126 half-rate samples, Q8 */
    o->tk_lfo = 12000u + (uint32_t)p[VS_M_WANDER] * 900u;    /* per half-rate sample */
    {   int s = p[VS_M_SINK] - 64; o->tk_rise = s > 0;        /* below 0 the tail falls by octaves, above it climbs */
        o->tk_sink = (s < 0 ? -s : s) * 150000; }
    o->tk_ret = p[VS_M_TRET] * p[VS_M_TRET] * 1040;
    if (o->tk_node) o->tk_ret = (int32_t)(((int64_t)o->tk_ret * (65536 + (o->tk_drive - 65536) / 2)) >> 16);   /* DRIVE thickens, it does not hide */
    /* ducking */
    o->dk_from = (p[VS_M_DKFROM] * VS_NDKFROM) >> 7;
    o->dk_depth = p[VS_M_DKDEPTH] * 132104;
    o->dk_tank = p[VS_M_DKTANK] * 132104;
    dirt_setup(&o->d, p[VS_M_DRIVE], 0, 0, 64, p[VS_M_DRIVE] ? 127 : 0, 16);
    o->tone = tone_q30(p[VS_M_TONE]);
    o->out = p[VS_M_OUT] * p[VS_M_OUT] * 1248;
    unsigned bpm = p[VS_M_TEMPO] ? p[VS_M_TEMPO] : 120;
    o->step_q8 = 169344000u / bpm;                           /* samples per 16th, Q8 */
    o->swing_q16 = p[VS_M_SWING] * 170;                      /* up to 0.33 */
    o->dk_inc = (int32_t)(Q24 / ((o->step_q8 * rel_32nds[(p[VS_M_DKREL] * VS_DK_RELS) >> 7]) >> 9));
}

/* ------------------------------------------------------------------ */
/* Defaults                                                            */
/* ------------------------------------------------------------------ */
static const uint8_t default_kit[VS_TRACKS][VS_NPARAM] = {
    { /* BASS: two saws and a square an octave down, hard and dark: a place to start */
      53, 36, 0, 10,   53, 64, 74, 104,   74, 33, 60, 104,   44, 44, 92, 24,   0, 70, 44, 44,
      0, 90, 108, 42,   48, 32, 30, 64,   0, 18, 90, 84,   92, 64, 116, 4 },
    { /* LEAD: haunting: a voice that slides between its vowels */
      83, 72, 30, 60,   38, 84, 58, 70,   70, 64, 72, 90,   86, 30, 72, 13,   30, 90, 100, 80,
      36, 90, 116, 90,   14, 10, 20, 64,   70, 96, 50, 40,   112, 64, 127, 44 },
    { /* DRONE: a minor stack behind stone, breathing slowly */
      56, 36, 90, 80,   16, 44, 60, 20,   36, 70, 24, 80,   62, 24, 78, 40,   90, 90, 96, 96,
      84, 90, 118, 92,   24, 10, 20, 64,   70, 92, 96, 40,   80, 64, 127, 30 },
};
/* The other built-in sounds: a name, the parameters in vs_param order, and one
 * LFO (DEST as a sound entry + 1, RATE, DEPTH, SHAPE; DEST 0 is off). A track's
 * first built-in is default_kit's. */
struct builtin { char name[VS_NAME_LEN]; uint8_t param[VS_NPARAM], lfo[4]; };
static const char builtin_first[VS_TRACKS][VS_NAME_LEN] = { "OBSIDIAN    ", "WIDOW       ", "MAUSOLEUM   " };
static const struct builtin builtins[VS_TRACKS][VS_BUILTIN - 1] = {
    { /* BASS */
      { "LEVIATHAN   ",   /* doom: it surfaces slowly and churns while it is held */
        { 74, 36, 4, 44,   53, 64, 80, 112,   96, 33, 56, 112,   48, 70, 78, 20,   30, 104, 96, 60,
          4, 110, 122, 66,   78, 96, 50, 64,   0, 26, 84, 60,   86, 64, 127, 4 },
        { VS_CUT + 1, 4, 86, 1 } },
      { "IRON LUNG   ",   /* industrial: folded metal that gasps in eighths */
        { 117, 36, 8, 0,   74, 64, 70, 90,   53, 33, 60, 100,   48, 60, 94, 10,   0, 62, 20, 36,
          0, 86, 96, 34,   70, 53, 36, 64,   0, 16, 60, 90,   112, 64, 104, 8 },
        { VS_CUT + 1, 1, 80, 2 } },
      { "HEARTBEAT   ",   /* dance: nearly all filter, singing down into a thump like a kick drum */
        { 10, 36, 0, 0,   10, 33, 64, 84,   10, 64, 64, 0,   16, 112, 102, 0,   0, 46, 0, 30,
          0, 84, 0, 46,   84, 10, 30, 64,   0, 6, 0, 60,   120, 64, 110, 0 },
        { 0, 3, 64, 0 } },
      { "NIGHT DRIVE ",   /* dance: a tight, rubbery pluck for sixteenths */
        { 53, 36, 0, 0,   96, 64, 72, 90,   53, 33, 60, 100,   30, 76, 100, 40,   0, 58, 4, 36,
          0, 80, 50, 32,   46, 10, 40, 64,   0, 10, 70, 96,   104, 64, 80, 8 },
        { 0, 3, 64, 0 } },
      { "ABYSS       ",   /* haunting: a slow, round swell from underneath */
        { 10, 36, 2, 60,   32, 64, 70, 60,   10, 33, 64, 80,   44, 16, 74, 20,   60, 96, 80, 80,
          50, 100, 120, 90,   36, 10, 20, 64,   30, 46, 60, 40,   108, 64, 127, 0 },
        { 0, 3, 64, 0 } },
    },
    { /* LEAD */
      { "MUSIC BOX   ",   /* haunting: small, cold, and a little out of tune */
        { 109, 90, 8, 0,   12, 64, 90, 64,   70, 64, 73, 60,   104, 14, 70, 13,   0, 76, 50, 70,
          0, 110, 30, 100,   16, 10, 0, 64,   40, 100, 40, 60,   120, 64, 124, 46 },
        { VS_X3 + 1, 3, 76, 0 } },
      { "REQUIEM     ",   /* haunting: a pipe organ in a drowned church */
        { 96, 54, 50, 20,   38, 90, 64, 64,   74, 95, 67, 70,   88, 14, 66, 13,   20, 80, 120, 70,
          24, 90, 124, 76,   20, 10, 20, 64,   60, 84, 60, 40,   100, 64, 127, 30 },
        { 0, 3, 64, 0 } },
      { "BONESAW     ",   /* heavy: sync torn through a fuzz */
        { 45, 54, 40, 40,   90, 74, 96, 80,   60, 64, 78, 104,   84, 44, 84, 13,   4, 90, 90, 60,
          2, 90, 120, 60,   72, 96, 40, 64,   40, 60, 60, 60,   92, 64, 124, 40 },
        { 0, 3, 64, 0 } },
      { "CHAIN       ",   /* struck metal: the snare, the hats, the clank */
        { 122, 60, 64, 0,   115, 100, 100, 40,   80, 82, 90, 100,   92, 30, 74, 38,   0, 66, 30, 56,
          0, 92, 10, 66,   96, 117, 40, 64,   0, 44, 20, 90,   122, 64, 120, 60 },
        { 0, 3, 64, 0 } },
      { "ACID VEIN   ",   /* dance: a resonant line that bites on the accents */
        { 18, 54, 60, 30,   64, 80, 90, 60,   40, 64, 70, 40,   52, 96, 100, 13,   0, 64, 10, 40,
          0, 90, 60, 40,   60, 10, 40, 64,   10, 46, 50, 100,   104, 64, 84, 30 },
        { VS_CUT + 1, 6, 84, 1 } },
    },
    { /* DRONE */
      { "GHOST CHOIR ",   /* haunting: many voices, none of them close */
        { 88, 54, 110, 90,   40, 46, 80, 40,   50, 96, 70, 100,   72, 30, 74, 30,   100, 90, 100, 100,
          96, 90, 118, 98,   10, 10, 20, 64,   100, 108, 80, 30,   86, 64, 127, 40 },
        { VS_INDEX + 1, 6, 84, 0 } },
      { "COLD AIR    ",   /* haunting: more wind than note */
        { 24, 54, 120, 90,   72, 40, 100, 50,   44, 110, 122, 110,   70, 50, 72, 40,   100, 90, 100, 100,
          96, 90, 120, 100,   8, 10, 20, 64,   40, 112, 80, 20,   90, 64, 127, 30 },
        { VS_CUT + 1, 6, 92, 0 } },
      { "WALL OF ASH ",   /* heavy: fifths through an amp that is on fire */
        { 24, 36, 70, 10,   16, 56, 30, 80,   20, 20, 8, 30,   78, 20, 74, 10,   0, 100, 90, 50,
          0, 110, 122, 52,   100, 96, 46, 64,   20, 34, 80, 50,   78, 64, 122, 22 },
        { 0, 3, 64, 0 } },
      { "RAVE KNIFE  ",   /* dance: a short minor stab in a black room */
        { 56, 54, 100, 0,   16, 66, 30, 40,   60, 20, 0, 40,   50, 40, 104, 20,   0, 64, 10, 50,
          0, 74, 20, 56,   50, 10, 40, 64,   80, 70, 60, 60,   96, 64, 80, 50 },
        { 0, 3, 64, 0 } },
      { "ENGINE ROOM ",   /* dance: machinery that pumps in eighths */
        { 40, 36, 80, 20,   48, 64, 30, 70,   60, 50, 10, 60,   54, 56, 84, 30,   4, 90, 90, 60,
          4, 90, 120, 50,   60, 32, 30, 64,   30, 50, 120, 40,   78, 64, 120, 30 },
        { VS_CUT + 1, 1, 88, 2 } },
    },
};
static const uint8_t default_master[VS_NMPARAM] = {
    40, 84, 110, 92,     /* chorus */
    100, 78, 92, 46,     /* tank: dense, regen, time, tone */
    40, 48, 44, 52,      /* node: a little drive, GRIT, wander, a slow sink */
    5, 100, 82, 84,      /* duck: AUTO, depth, 1/8D, the tank too */
    104, 14, 120, 112,   /* output: tank return, dirt, tone, out */
    90, 0, 4, 1          /* tempo 90, swing, key E, phrygian */
};

/* ---- the stock project ----
 * It stands on its own: twelve patterns, each with three built-in sounds, how
 * loud they are, its effects and its notes, and the song that plays them all.
 * The notes are pairs: what, then for how many steps (the character less '0').
 * What: '.' nothing, '-' the last note goes on, '0'-'?' step 0-15 of the scale,
 * '@'-'O' the same accented, 'P'-'_' rolled, '`'-'o' both. A '!'-'(' in front
 * is that step's bend (1-3 up, 4-6 down) or, on DRONE, its stack. '|' ends a
 * track: BASS, LEAD, DRONE. */
static const char stock_name[] = "DEAD PARADE ";
static const uint8_t stock_global[VS_NMPARAM - VS_NFX] = { 124, 0, 2, 1 };   /* 124 BPM (the slow ones go at half of it), D phrygian */
static const uint8_t stock_fx[][VS_NFX] = {
    { 24, 90, 120, 80,   122, 98, 116, 44,   20, 16, 60, 56,   30, 60, 72, 40,   104, 0, 118, 112 },   /* a crypt */
    { 20, 96, 124, 90,   120, 106, 112, 70,   24, 16, 80, 88,   30, 60, 72, 40,   104, 0, 120, 112 },   /* the same, with the tail climbing out of it */
    { 40, 70, 110, 50,   100, 84, 100, 38,   60, 48, 40, 48,   30, 80, 72, 60,   80, 30, 114, 106 },   /* a hall of amplifiers */
    { 60, 60, 110, 30,   90, 60, 44, 50,   70, 112, 10, 64,   5, 90, 56, 90,   70, 34, 122, 106 },   /* a steel room */
    { 50, 70, 120, 50,   84, 74, 66, 56,   40, 48, 20, 64,   5, 112, 72, 100,   74, 22, 124, 108 },   /* a club */
    { 50, 70, 120, 60,   104, 92, 96, 56,   40, 48, 30, 72,   5, 120, 72, 120,   92, 18, 124, 108 },   /* a club under a cathedral */
};
static const struct { uint8_t sound[VS_TRACKS], level[VS_TRACKS], fx; const char *notes; } stock[] = {
    /* ---- haunting ---- */
    { { 5, 1, 0 }, { 84, 106, 84 }, 0,   /* 1 a lullaby in an empty house */
      "0H.85@3<14|734352482343120873839284745343A208|0P!5@&3@|" },
    { { 5, 0, 1 }, { 98, 110, 86 }, 0,   /* 2 someone sings underneath the floor */
      "@P1@0@|.8D8!-4-4.87:%-658$-8|%0P'1@#0@|" },
    { { 5, 1, 2 }, { 92, 104, 98 }, 1,   /* 3 nothing but air, and a bell that never lands twice in the same place */
      "0@.H18.@|;7.585.9>3.;|$0P#3@!1@|" },
    { { 3, 2, 0 }, { 112, 96, 80 }, 0,   /* 4 the procession: a heartbeat and an organ */
      "@30=|465248261228365278H878|#0@!5@&3@%0@|" },
    /* ---- heavy ---- */
    { { 0, 3, 3 }, { 96, 84, 82 }, 2,   /* 5 the riff */
      "@6042313@<.4@6045343A8$-8|.P7<!-488$-8|@6042313@<.4@6045343A808|" },
    { { 2, 4, 3 }, { 98, 116, 72 }, 3,   /* 6 the foundry: a gallop, and chains on the backbeat */
      "@20101@20101@20101A222@20101@20101@20101Q1Q1P2|.4@2.6@2P1.1.4@2.34102@2P1T1|@3.9A4@3.9E4|" },
    { { 1, 0, 3 }, { 92, 86, 74 }, 2,   /* 7 it crawls */
      "@D!-6-6A808@8&-8|.@@<!-4.@48$-8|%0P!1@%0@|" },
    { { 0, 3, 3 }, { 98, 92, 82 }, 2,   /* 8 the storm: everything at once, picked as fast as it goes */
      "@101010101010101@1010101P1P10101E151515151515151D1414141Q1Q11111|G<847848I<847858|@@!E8!D4!A4|" },
    /* ---- dark, and it dances ---- */
    { { 3, 4, 4 }, { 122, 108, 106 }, 4,   /* 9 the door: four to the floor */
      "@4@4@4@301|.291.1@1.191.1.29191@1.19191|.2@1.3@1.301.201A2.2@1.3@1.301.2!51!A2|" },
    { { 4, 5, 0 }, { 110, 100, 80 }, 4,   /* 10 the tunnel: a rolling bass that never stops */
      "@1017101@1010171@1017101@1110161@1017101@1010171@1018101A111X111|.671H2.7.371.242E2.442|#0P!5@!1@|" },
    { { 3, 5, 4 }, { 122, 98, 98 }, 4,   /* 11 the needle: acid in three against four */
      "@4@4@4@4|@1017101A201.101D1!-101@1.181710101#@2.1011161|.3@1.201.701.1.3@1.201.3!A2.4|" },
    { { 3, 1, 5 }, { 122, 96, 98 }, 5,   /* 12 the last dance: the lullaby comes back */
      "@301@4@301@20111|G343524823431208G3839284745343A208|#0@!58&34!14|" },
};
/* What else each one has: pattern << 2 | track, step, setting, value for a lock; step SET_KIT: that
 * byte of the pattern's sound; track 3: that byte of its punch-in lane */
enum { SET_KIT = 0xff, KIT_FX = offsetof(struct vs_kit, fx), KIT_LFO = offsetof(struct vs_kit, lfo) };
static const uint8_t stock_set[][4] = {
    { 2 << 2 | 0, SET_KIT, VS_NPARAM + VS_TUNE, 72 }, { 6 << 2 | 0, SET_KIT, VS_NPARAM + VS_TUNE, 54 }, { 6 << 2 | 0, SET_KIT, VS_NPARAM + VS_DRIVE, 84 },
    { 6 << 2 | 0, SET_KIT, VS_NPARAM + VS_DTYPE, 117 }, { 6 << 2 | 0, SET_KIT, KIT_FX + VS_M_SINK, 24 }, { 7 << 2 | 0, SET_KIT, VS_GATE, 70 },
    { 7 << 2 | 0, SET_KIT, VS_NPARAM + VS_TUNE, 72 }, { 7 << 2 | 0, SET_KIT, KIT_LFO + 12, VS_LEVEL + 1 }, { 7 << 2 | 0, SET_KIT, KIT_LFO + 13, 0 },
    { 7 << 2 | 0, SET_KIT, KIT_LFO + 14, 34 }, { 7 << 2 | 0, SET_KIT, KIT_LFO + 15, 3 }, { 8 << 2 | 3, 0, 5, 192 },
    { 9 << 2 | 0, SET_KIT, VS_NPARAM * 2 + VS_DUCK, 127 }, { 9 << 2 | 0, 14, VS_CUT, 44 }, { 9 << 2 | 0, 15, VS_CUT, 56 },
    { 9 << 2 | 0, 28, VS_CUT, 40 }, { 9 << 2 | 0, 29, VS_CUT, 50 }, { 9 << 2 | 0, 30, VS_CUT, 62 },
    { 9 << 2 | 0, 31, VS_CUT, 76 }, { 10 << 2 | 1, 8, VS_CUT, 72 }, { 10 << 2 | 1, 11, VS_CUT, 84 },
    { 10 << 2 | 1, 13, VS_CUT, 66 }, { 10 << 2 | 1, 17, VS_CUT, 98 }, { 10 << 2 | 1, 21, VS_CUT, 36 },
    { 10 << 2 | 3, 0, 1, 240 }, { 11 << 2 | 0, SET_KIT, VS_NPARAM + VS_TUNE, 90 }, { 11 << 2 | 0, SET_KIT, VS_NPARAM + VS_DRIVE, 46 },
};
/* end of the stock project */
VS_CTRL static uint8_t bend_slide(unsigned t) { return t == VS_DRONE_T ? 72 : (uint8_t)(20 + 8 * t); }
VS_CTRL static void bend_defaults(struct vs_state *s) { for (unsigned t = 0; t < VS_TRACKS; ++t) { s->bend[t][0] = 12; s->bend[t][1] = bend_slide(t); } }
/* The sound in use becomes pattern q's, or the other way round */
_Static_assert(offsetof(struct vs_kit, lfo) == offsetof(struct vs_state, mparam) + VS_NFX, "a kit starts as the state does");
VS_CTRL static void kit_put(struct vs_state *s, unsigned q)
{
    struct vs_kit *k = &s->kit[q];
    copy(k, s, sizeof k->param + sizeof k->fx); copy(k->lfo, s->lfo, sizeof k->lfo); copy(k->bend, s->bend, sizeof k->bend);
}
VS_CTRL static void kit_get(unsigned q)
{
    const struct vs_kit *k = &st.kit[q];
    copy(&st, k, sizeof k->param + sizeof k->fx); copy(st.lfo, k->lfo, sizeof k->lfo); copy(st.bend, k->bend, sizeof k->bend);
}
VS_CTRL static void kit_all(struct vs_state *s) { for (unsigned q = 0; q < VS_PATTERNS; ++q) kit_put(s, q); }
/* The shipped sounds, every pattern empty (length 16), no locks or LFOs */
VS_CTRL static void kit_defaults(void)
{
    uint8_t *z = (uint8_t *)&st;
    for (unsigned i = 0; i < sizeof st; ++i) z[i] = 0;
    for (unsigned i = 0; i < VS_PATTERNS; ++i)
        for (unsigned t = 0; t < VS_TRACKS; ++t) st.pattern[i].length[t] = 16;
    for (unsigned t = 0; t < VS_TRACKS; ++t)
        for (unsigned p = 0; p < VS_NPARAM; ++p) st.param[t][p] = default_kit[t][p];
    for (unsigned p = 0; p < VS_NMPARAM; ++p) st.mparam[p] = default_master[p];
    for (unsigned t = 0; t < VS_TRACKS; ++t)
        for (unsigned i = 0; i < 2; ++i) { st.lfo[t][i][1] = 3; st.lfo[t][i][2] = 64; }
    bend_defaults(&st);
    st.slot = 0xff;
    st.link = VS_LINK_CLOCK | VS_LINK_PATTERN | VS_LINK_MOVES;
    for (unsigned q = 0; q < VS_PATTERNS; ++q)
        for (unsigned i = 0; i < VS_LOCKS; ++i) st.lock[q][i].step = 0xff;
    kit_all(&st);
}
/* ---- one track's sound on its own (the FILES page) ---- */
VS_CTRL void vs_sound_get(unsigned t, struct vs_sound *s)
{
    copy(s->param, st.param[t], VS_NPARAM); copy(s->lfo, st.lfo[t], 8); copy(s->bend, st.bend[t], 2);
}
VS_CTRL void vs_sound_set(unsigned t, const struct vs_sound *s)
{
    copy(st.param[t], s->param, VS_NPARAM); copy(st.lfo[t], s->lfo, 8); copy(st.bend[t], s->bend, 2);
    recompute_track(t);
}
VS_CTRL int vs_sound_builtin(unsigned t, unsigned i, struct vs_sound *s)
{
    if (t >= VS_TRACKS || i >= VS_BUILTIN) return 0;
    const struct builtin *b = &builtins[t][i ? i - 1u : 0];
    const char *name = i ? b->name : builtin_first[t]; const uint8_t *p = i ? b->param : default_kit[t];
    copy(s->name, name, VS_NAME_LEN); copy(s->param, p, VS_NPARAM);
    for (unsigned k = 0; k < 8; ++k) s->lfo[k >> 2][k & 3u] = k < 4 && i ? b->lfo[k] : (k & 3u) == 1 ? 3 : (k & 3u) == 2 ? 64 : 0;
    s->bend[0] = 12; s->bend[1] = bend_slide(t);
    return 1;
}
VS_CTRL static void set_title(const char *s) { for (unsigned i = 0; i < VS_NAME_LEN; ++i) st.name[i] = *s ? *s++ : ' '; }
const char *vs_stock_name(unsigned i) { return i < VS_STOCKS ? stock_name : 0; }
VS_CTRL void vs_engine_load_stock(void)
{
    kit_defaults();
    copy(st.name, stock_name, VS_NAME_LEN); copy(st.mparam + VS_NFX, stock_global, sizeof stock_global);
    st.song_len = sizeof stock / sizeof stock[0];
    for (unsigned q = 0; q < st.song_len; ++q) {
        struct vs_pattern *p = &st.pattern[q]; struct vs_kit *k = &st.kit[q];
        const char *c = stock[q].notes;
        copy(k->fx, stock_fx[stock[q].fx], VS_NFX);
        for (unsigned t = 0; t < VS_TRACKS; ++t, ++c) {
            unsigned at = 0, last = 0;
            struct vs_sound s;
            vs_sound_builtin(t, stock[q].sound[t], &s);
            copy(k->param[t], s.param, VS_NPARAM); copy(k->lfo[t], s.lfo, sizeof s.lfo);
            k->param[t][VS_LEVEL] = stock[q].level[t];
            while (*c != '|') {
                unsigned x = 0, w, len;
                if (*c < '-') x = (unsigned)(*c++ - ' ') << 5;
                w = (unsigned)*c++; len = (unsigned)*c++ - '0';
                if (w >= '0') {
                    w -= '0'; last = at;
                    p->steps[t][at] = (uint8_t)(VS_STEP_ON | (w & 15u) << 4 | (w >> 4 & 1u) << 1 | (w >> 5) << 2);
                    x |= len > VS_LEN_HOLD ? VS_LEN_HOLD : len - 1u;
                } else if (w == '-') p->ext[t][last] = (uint8_t)(p->ext[t][last] + len);
                p->ext[t][at] = (uint8_t)x;
                at += len;
            }
            p->length[t] = (uint8_t)at;
        }
        st.song[q].pattern = (uint8_t)q; st.song[q].bars = 8;   /* twice through the longest */
    }
    for (unsigned i = 0; i < sizeof stock_set / sizeof stock_set[0]; ++i) {
        const uint8_t *l = stock_set[i]; const unsigned q = l[0] >> 2, t = l[0] & 3u;
        if (l[1] == SET_KIT) ((uint8_t *)&st.kit[q])[l[2]] = l[3];
        else if (t == VS_TRACKS) st.punch[q][l[2]] = l[3];
        else vs_lock_set(q, l[1], t, l[2], l[3]);
    }
    kit_get(0);
}
/* NEW PROJECT: the same sounds, nothing in any pattern, no song */
VS_CTRL void vs_engine_new_project(void) { kit_defaults(); set_title("NEW DEPTHS"); }

/* ---- LFOs (panel task) ----
 * Each track has two. DEST is one of the track's sound entries (as its
 * pages list them), RATE a note length synced to the tempo, DEPTH up to
 * +-64 steps of that parameter, SHAPE sine, triangle, saw, square or
 * random. They move the track's working sound (coef) and leave its
 * settings alone, so a save keeps what you set. The next pattern's sound is
 * worked out here too, its LFOs where they will be. */
static const uint8_t lfo_16ths[VS_LFO_RATES] = { 1, 2, 4, 8, 16, 32, 64, 128 };
static const char *const lfo_rate_text[VS_LFO_RATES] = { "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS", "8 BARS" };
static const char *const lfo_shape_text[VS_LFO_SHAPES] = { "SINE", "TRI", "SAW", "SQUARE", "RANDOM" };
VS_CTRL const char *vs_lfo_rate_name(unsigned r) { return lfo_rate_text[r < VS_LFO_RATES ? r : 0]; }
VS_CTRL const char *vs_lfo_shape_name(unsigned s) { return lfo_shape_text[s < VS_LFO_SHAPES ? s : 0]; }
static int16_t lfo_out[VS_TRACKS][2], lfo_rnd[VS_TRACKS][2];
static uint16_t lfo_last[VS_TRACKS][2];
static uint8_t lfo_was;                               /* tracks the LFOs moved last time */
static uint64_t lfo_acc, lfo_q16; static uint32_t lfo_was_at, lfo_at, lfo_seed = 0x2545f491u; static int lfo_run;
VS_CTRL int vs_lfo_value(unsigned t, unsigned i) { return t < VS_TRACKS && i < 2 ? lfo_out[t][i] : 0; }
/* The three tracks as their LFOs have them now: the sound playing, or the next */
VS_CTRL static void lfo_pass(int next, const uint8_t (*param)[VS_NPARAM], const uint8_t (*lfo)[2][4])
{
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        uint8_t p[VS_NPARAM];
        int any = next || (lfo_was >> t & 1u), moved = 0;   /* 1 once more after an LFO lets go: back to its settings */
        copy(p, param[t], VS_NPARAM);
        for (unsigned i = 0; i < 2; ++i) {
            const uint8_t *l = lfo[t][i];
            unsigned ph = (unsigned)((lfo_q16 / lfo_16ths[l[1] % VS_LFO_RATES]) & 0xffffu);
            int v;
            switch (l[3]) {
            case 1: v = ph < 32768u ? (int)(ph >> 6) - 256 : 768 - (int)(ph >> 6); break;   /* TRI */
            case 2: v = 256 - (int)(ph >> 7); break;                                          /* SAW, falling */
            case 3: v = ph < 32768u ? 256 : -256; break;                                      /* SQUARE */
            case 4:                                                                           /* RANDOM, held */
                if (!next && ph < lfo_last[t][i]) {
                    lfo_seed ^= lfo_seed << 13; lfo_seed ^= lfo_seed >> 17; lfo_seed ^= lfo_seed << 5;
                    lfo_rnd[t][i] = (int16_t)((int)(lfo_seed >> 20 & 511) - 256);
                }
                v = lfo_rnd[t][i]; break;
            default: v = lut_sin((uint32_t)ph << 16) >> 16; break;                            /* SINE */
            }
            if (!next) { lfo_last[t][i] = (uint16_t)ph; lfo_out[t][i] = (int16_t)v; }
            if (!l[0] || l[0] > VS_NPARAM || l[2] == 64) continue;
            any = moved = 1;
            unsigned d = l[0] - 1u;
            p[d] = (uint8_t)clampi32(p[d] + ((int)l[2] - 64) * v / 256, 0, 127);
        }
        if (!next && kit_live != kit_now) return;           /* the pattern changed under us: next time */
        if (any) compute_coef(next ? &next_coefs[t] : &coef[t], p, t);
        if (!next) lfo_was = (uint8_t)((lfo_was & ~(1u << t)) | (unsigned)moved << t);
    }
}
VS_CTRL void vs_lfo_tick(uint32_t now)
{
    lfo_acc += (uint64_t)(now - lfo_was_at) * st.mparam[VS_M_TEMPO]; lfo_was_at = now;   /* ms x BPM: a new TEMPO goes on from here */
    if (running != lfo_run) { lfo_run = running; if (running) lfo_acc = 0; }   /* PLAY: in step with the bar */
    int due = now - lfo_at >= 12u;
    if (due) { lfo_at = now; lfo_q16 = lfo_acc * 4u * 65536u / 60000u; }   /* 16ths, Q16 */
    if (kit_live != kit_now) {                              /* another pattern plays: its settings, for the panel */
        kit_put(&st, kit_live); kit_live = kit_now; kit_get(kit_live);
        wt_pick(0, st.param[VS_LEAD_T]); recompute_master(&m, st.mparam);   /* as they are already, unless a knob came between */
        lfo_was = 7; due = 1;
    }
    if (due) lfo_pass(0, (const uint8_t (*)[VS_NPARAM])st.param, (const uint8_t (*)[2][4])st.lfo);
    unsigned q = st.current;                                /* picked while stopped: now. Else what comes next */
    if (q == kit_live) q = pattern_after(1);
    if (q == kit_live || (!due && kit_ready == q)) return;
    if (kit_ready != q) kit_ready = 0xff;
    const struct vs_kit *k = &st.kit[q];
    uint8_t mp[VS_NMPARAM]; copy(mp, st.mparam, VS_NMPARAM); copy(mp, k->fx, VS_NFX);   /* tempo, swing, key and scale are the project's */
    wt_pick(1, k->param[VS_LEAD_T]);
    recompute_master(&next_m, mp);
    lfo_pass(1, k->param, k->lfo);
    __asm__ volatile("" ::: "memory");
    kit_ready = (uint8_t)q;
}

VS_CTRL void vs_engine_apply_all(void)
{
    kit_ready = 0xff; kit_live = kit_now = st.current;
    scale_build();
    for (unsigned t = 0; t < VS_TRACKS; ++t) recompute_track(t);
    recompute_master(&m, st.mparam);
}
VS_CTRL void vs_pattern_copy(unsigned to)
{
    const unsigned q = st.current;
    st.pattern[to] = st.pattern[q];
    copy(st.lock[to], st.lock[q], sizeof st.lock[to]); copy(st.punch[to], st.punch[q], sizeof st.punch[to]);
    kit_put(&st, to);
}
unsigned vs_pattern_live(void) { return kit_live; }

VS_CTRL void vs_engine_init(void)
{
    sin_unfold();
    for (unsigned s = 0; s < VS_SHAPES; ++s) for (unsigned k = 0; k < 4; ++k) shape_ram[s][k] = semi_mul(shape_semi[s][k]);
    for (unsigned t = 0; t < VS_TRACKS; ++t) voice[t].rng = 0x13572468u + 0x9e3779b9u * (t + 1u);
    for (unsigned k = 0; k < 4; ++k) { lay[k].mot = k * 0x3a000000u; lay[k].drift = k * 0x51000000u; }
    vs_engine_load_stock();
    vs_engine_apply_all();
    for (unsigned l = 0; l < TK_LINES; ++l) { tk_cur[l] = m.tk_len[l]; tk_gn[l] = m.tk_g[l]; }
}

void vs_flash_busy(int busy) { flash_busy = (uint8_t)(busy != 0); }
VS_CTRL void vs_curve_request(int target) { curve_target = (int8_t)(target < 0 ? -1 : (target < VS_TRACKS ? target : 0)); }
VS_CTRL unsigned vs_curve_read(int8_t out[64])
{
    int ct = curve_target;
    const struct vs_dirt *d = ct < 0 ? &m.d : &coef[ct].d;
    for (unsigned i = 0; i < 64; ++i) {
        int32_t x = (int32_t)(((int64_t)i * 2 * Q24) / 63) - Q24;
        int32_t y = dirt_static(d, x, 65536u);
        y = clampi32(y, -(Q24 + Q24 / 5), Q24 + Q24 / 5);
        out[i] = (int8_t)(((int64_t)y * 100) >> 24);
    }
    return (unsigned)d->type;
}

struct vs_state *vs_state(void) { return &st; }

/* ------------------------------------------------------------------ */
/* Control-context API                                                 */
/* ------------------------------------------------------------------ */
VS_CTRL static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

VS_CTRL void vs_param_set(unsigned t, unsigned p, int v)
{
    if (t >= VS_TRACKS || p >= VS_NPARAM) return;
    st.param[t][p] = (uint8_t)clampi(v, 0, 127);
    recompute_track(t);
}
VS_CTRL void vs_mparam_set(unsigned p, int v)
{
    if (p >= VS_NMPARAM) return;
    if (p == VS_M_TEMPO) v = clampi(v, 40, 250);
    else if (p == VS_M_LENGTH || p == VS_M_PATTERN) return;   /* key and scale: vs_key_step, vs_scale_step */
    else v = clampi(v, 0, 127);
    st.mparam[p] = (uint8_t)v;
    if (kit_live == kit_now) recompute_master(&m, st.mparam);
}

VS_CTRL static void ring_push(struct vs_ring *r, unsigned t, unsigned v, unsigned note)
{
    uint8_t h = r->head, next = (uint8_t)((h + 1) & 63);
    if (next == r->tail) return;              /* full: drop */
    r->track[h] = (uint8_t)t; r->vel[h] = (uint8_t)v; r->note[h] = (uint8_t)note;
    __asm__ volatile("" ::: "memory");
    r->head = next;
}
VS_CTRL void vs_trigger(unsigned t, unsigned v) { vs_trigger_note(t, v, 0); }
VS_CTRL void vs_trigger_note(unsigned t, unsigned v, unsigned note) { if (t < VS_TRACKS) ring_push(&ring_ui, t, v ? v : 1, note & 15u); }
VS_CTRL void vs_midi_note(unsigned t, unsigned note, unsigned v) { if (t < VS_TRACKS) ring_push(&ring_midi, t, v, 0x80u | (note & 127u)); }
VS_CTRL void vs_bend(unsigned t, int dir) { for (unsigned k = 0; k < VS_TRACKS; ++k) bend_hand[k] = (int8_t)(k == t ? dir : 0); }
void vs_midi_bend(unsigned t, int v) { bend_midi[t] = (int16_t)v; }
int vs_bend_now(unsigned t) { return bend_q16[t] >> 8; }
VS_CTRL uint8_t vs_bend_ext(unsigned e, int l) { return (uint8_t)((e & 31u) | (unsigned)(l < 0 ? 3 - l : l) << 5); }
VS_CTRL void vs_duck_hit(unsigned t, unsigned v) { if (t < 8u) { dk_vel[t] = (uint8_t)v; ++dk_cnt[t]; } }
void vs_link_alive(void) { ++link_seq; }
static volatile uint16_t link_cue;
void vs_link_cue(unsigned v) { link_cue = (uint16_t)(((link_cue >> 8) % 255u + 1u) << 8 | (v & 127u)); }   /* the count skips 0 */
unsigned vs_link_cue_now(void) { return link_cue; }
void vs_link_perf(unsigned mask) { link_mask = st.link & VS_LINK_MOVES ? mask : 0; }
int vs_linked(void) { return link_idle < 2u * VS_SR; }
unsigned vs_duck_view(void) { return dk_view; }
unsigned vs_duck_lane(void) { return dk_lane; }
unsigned vs_tank_view(void) { return tank_view; }
VS_CTRL void vs_note_name(unsigned t, unsigned note, char out[5])
{
    static const char nm[] = "C C#D D#E F F#G G#A A#B ";
    int c = tune_semi(t < VS_TRACKS ? st.param[t][VS_TUNE] : 0) + STEP_SEMIS[note & 15u] + 4;
    if (t < VS_TRACKS) c -= key_shift(st.param[t][VS_TUNE], t);
    int k = 0;
    out[k++] = nm[(c % 12) * 2];
    if (nm[(c % 12) * 2 + 1] != ' ') out[k++] = '#';
    out[k++] = (char)('0' + c / 12); out[k] = 0;
}
/* External MIDI clock. The MIDI task counts the pulses, 24 a beat. Over
 * Bluetooth they come in clumps, up to 15 ms late, so no step waits for its
 * pulse: the audio side fits a line through the last 64 or so (clk_due, when
 * the next one should come, and clk_len, the time between two) and the steps
 * play from the line. Times are samples, Q8, and wrap. */
#define CLK_N 64u
#define CLK_FAR (25 * 11290)                              /* 25 ms: more than a late pulse, the tempo has changed */
static volatile uint32_t clk_count, clk_base;             /* pulses; and as many at PLAY */
static uint32_t clk_seen, clk_now, clk_due, clk_idle = 1u << 30;
static volatile uint32_t clk_len; static volatile int32_t clk_wob;
static volatile uint8_t clk_n; static uint8_t clk_p, clk_far;     /* pulses the line rests on; since PLAY; times too far off in a row */
void vs_clock_pulse(void) { ++clk_count; }
void vs_transport(int run) { clk_base = clk_count; run_request = run ? 1 : 0; }
int vs_clock_wobble(void) { return clk_idle < VS_SR / 2 ? clk_wob / 11290 : -1; }
VS_CTRL unsigned vs_clock_tempo(void)
{
    uint32_t len = clk_len, q = clk_n == CLK_N && len ? 451584000u / len : 0;
    return q >= 40u * 16u && q <= 250u * 16u ? q : 0;
}
VS_AUDIO_CODE static void clock_follow(unsigned frames)
{
    clk_now += frames << 8;
    if (clk_idle < (1u << 30)) clk_idle += frames;
    unsigned one = 1;                                       /* pulses that come at once count as one */
    for (uint32_t g = clk_count; clk_seen != g; ++clk_seen) {
        if (clk_idle >= VS_SR / 2) clk_n = clk_far = 0;
        clk_idle = 0;
        int32_t e = (int32_t)(clk_now - clk_due), a = e < 0 ? -e : e;
        if (!clk_n || !clk_p) { clk_due = clk_now; e = a = 0; if (!clk_n) { clk_len = m.step_q8 / 6u; clk_wob = 0; } }
        clk_wob = a > clk_wob ? a : clk_wob - (clk_wob >> 7);
        if (a < CLK_FAR || clk_n < 8u) clk_far = 0;
        else if ((clk_far += (uint8_t)one) < 4u) e = 0;     /* a hold-up on the way, and the clump after it: carry on */
        else clk_n = 4;                                     /* a new tempo: learn it fast */
        one = 0;
        /* the gains of a least-squares line through n points; once the tempo is known, PLAY only moves the line */
        int32_t n = clk_n < CLK_N ? ++clk_n : CLK_N, d = n * (n + 1), k = 4 * n - 2;
        if (clk_p < 16u && ++clk_p && n == CLK_N) k = d / clk_p;
        clk_len += (uint32_t)(e * 6 / d);
        clk_due += clk_len + (uint32_t)(e / d * k);
    }
}
void vs_song_from(unsigned e) { song_from = (uint8_t)(e < VS_SONG_LEN ? e : 0); }
VS_CTRL void vs_song_status(unsigned *e, unsigned *b)
{
    int on = running && st.song_on && st.song_len;
    *e = on ? song_pos : 0xffu; *b = on ? song_bar : 0u;
}
int vs_running(void) { return running; }
void vs_perf(unsigned mask) { perf_mask = mask; }
static volatile unsigned lane_now;
unsigned vs_lane_now(void) { return running ? lane_now : 0; }
unsigned vs_perf_now(void) { return perf_mask | link_mask | (vs_lane_now() & 7u); }
static volatile unsigned hold_mask;                 /* tracks whose key is down */
void vs_hold(unsigned mask) { hold_mask = mask; }
VS_CTRL void vs_pattern_select(unsigned i)
{
    if (i >= VS_PATTERNS) return;
    if (!running) { st.current = (uint8_t)i; pattern_pending = 0xff; }
    else pattern_pending = (uint8_t)i;
}
unsigned vs_pattern_pending(void) { return pattern_pending; }
unsigned vs_track_position(unsigned t) { return t < VS_TRACKS ? pos_view[t] : 0; }
unsigned vs_track_activity(unsigned t) { return t < VS_TRACKS ? activity[t] : 0; }
unsigned vs_cut_now(unsigned t) { return (unsigned)voice[t].cut_now >> 16; }
unsigned vs_track_hits(unsigned t) { return t < VS_TRACKS ? hit_count[t] : 0; }
unsigned vs_output_peak(void) { return peak_view; }

VS_CTRL void vs_record_hit(unsigned t, unsigned accent) { vs_record_note(t, accent, 0); }
VS_CTRL void vs_record_note(unsigned t, unsigned accent, unsigned note)
{
    if (t >= VS_TRACKS || !running) return;
    struct vs_pattern *p = &st.pattern[st.current];
    unsigned len = p->length[t] ? p->length[t] : 16;
    uint32_t now = tick, target = now;
    /* Past the half-way point of the current step: belongs to the next one. */
    if (countdown < current_step_len / 2) {
        target = now + 1;
        skip_tick[t] = target; skip_valid[t] = 1;   /* already heard it live */
    }
    unsigned pos = (unsigned)(target % len);
    p->steps[t][pos] = (uint8_t)(VS_STEP_ON | (accent ? VS_STEP_ACCENT : 0) | (note & 15u) << 4);
    p->ext[t][pos] = t == VS_DRONE_T ? VS_LEN_HOLD : p->ext[t][pos] & 0xe0u;   /* a bend stays */
}

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */
VS_INLINE int32_t white_s(uint32_t *s)              /* Q24, -1..1 */
{
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x;
    return (int32_t)x >> 7;
}

/* A note: len steps long (VS_LEN_HOLD + 1: until the next one) */
VS_RARE void voice_trigger(unsigned t, unsigned vel, int accent_step, unsigned note, unsigned len, unsigned shape)
{
    hit_count[t] = (uint8_t)(hit_count[t] + 1u);
    struct vs_voice *v = &voice[t];
    const struct vs_coef *c = next_coef ? next_coef : &coef[t];
    next_coef = 0;
    v->vc = c;
    int32_t vn = (int32_t)vel * 132104;
    v->gain = Q24 - MULQ(c->accent, Q24 - vn, 24);
    v->drive_boost = accent_step ? 65536u + (uint32_t)(MULQ(c->accent, K_Q24(0.6), 24) >> 8) : 65536u;
    v->note = (int)note; v->shape = shape; v->live = 0; v->midi = 0;
    uint64_t f;
    if (note & 0x80u) {                                     /* a MIDI note, whatever the key */
        int s = (int)(note & 127u) - 16; if (s < 0) s = s % 12 + 12;
        f = ((uint64_t)(2006434u << (s / 12)) * semi_q15[s % 12]) >> 15;
        v->midi = (int)(note & 127u) + 1;
    } else f = ((((uint64_t)c->freq_inc * STEP_MUL[note & 15u]) >> 16) * c->key_mul) >> 16;
    v->target = f > 0x3fffffffu ? 0x3fffffffu : (uint32_t)f;
    if (!v->inc || !c->glide || v->amp < (Q30 >> 9)) v->inc = v->target;   /* GLIDE is between notes that touch */
    v->senv = Q30;
    v->astage = v->fstage = 1;                            /* attack from where it is, phases running on: no click */
    v->fbump = accent_step ? c->f_acc : 0;
    int step = (int)(m.step_q8 >> 8);
    v->gate_left = len > VS_LEN_HOLD ? 1 << 30 : (int)(len - 1u) * step + step * c->gate / 256 + 1;
}

VS_AUDIO_CODE int vs_bend_level(unsigned ext) { const int k = (int)(ext >> 5 & 7u); return k < 4 ? k : 3 - k; }
VS_AUDIO_CODE int vs_bend_semis(unsigned t, int l) { const int r = st.bend[t][0], a = l < 0 ? -l : l, b = a > 2 || a > r ? r : a; return l < 0 ? -b : b; }
/* The pitch slides to where the hand, else this step, wants it, plus the wheel */
VS_SHARED void bend_run(unsigned t, unsigned n)
{
    const int hand = bend_hand[t] * 3, v = st.bend[t][1];
    const int32_t to = vs_bend_semis(t, hand ? hand : running ? bend_step[t] : 0) * 65536 + bend_midi[t] * st.bend[t][0] * 8;
    int32_t b = bend_q16[t], diff = to - b;
    b = iabs(diff) < 2000 ? to : b + diff * (int32_t)n / (200 + v * v * 3);    /* 5 ms to a second */
    bend_q16[t] = b;
    if (!b) { bend_mul[t] = 0; return; }
    b = clampi32(b + (36 << 16), 0, (72 << 16) - 1);
    const unsigned s = (unsigned)b >> 16, o = s / 12u, k = s % 12u; const uint32_t lo = semi_q15[k], hi = k < 11u ? semi_q15[k + 1u] : 65536u;
    bend_mul[t] = (lo + ((hi - lo) * (((uint32_t)b & 0xffffu) >> 1) >> 15)) << o;
}
/* a voice's pitch over this run: its glide, bent */
VS_SHARED uint32_t pitch_run(unsigned t, struct vs_voice *v, const struct vs_coef *c)
{
    if (v->inc != v->target) {
        int64_t d = (int64_t)v->inc - (int64_t)v->target;
        d = (d * c->glide) >> 30;
        v->inc = c->glide && (d > 256 || d < -256) ? (uint32_t)((int64_t)v->target + d) : v->target;
    }
    if (!bend_mul[t]) return v->inc;
    const uint64_t f = ((uint64_t)v->inc * bend_mul[t]) >> 18;
    return f > 0x3fffffffu ? 0x3fffffffu : (uint32_t)f;
}

/* a duck: down to `vel` (Q24), then back over RELEASE */
VS_RARE void duck_go(int32_t vel) { dk_lvl = vel; dk_ph = Q24; dk_lane = (uint16_t)(dk_lane | 1u << ((tick ? tick - 1u : 0u) & 15u)); }

/* Where one pattern's sound cuts to the next, what is still ringing would jump:
 * a click. So the jump is taken out of the mix and let back in over a few ms. */
static uint8_t seam_new; static int32_t seam[2], seam_last[2];
VS_RARE void seam_run(int32_t *o, unsigned n)
{
    for (unsigned s = 0; s < 2; ++s, ++o) {
        int32_t c = seam_new ? seam_last[s] - o[0] : seam[s];
        if (c) VS_NO_UNROLL for (unsigned k = 0; k < n; ++k) { o[2 * k] = clampi32(o[2 * k] + c, -8388607, 8388607); c = c * 127 / 128; }
        seam[s] = c; seam_last[s] = o[2 * (n - 1u)];
    }
    seam_new = 0;
}
/* The pattern has changed: its sound comes in whole. A note with locks keeps them till the next. */
VS_RARE void kit_flip(void)
{
    if (kit_ready != st.current) return;                    /* nothing new, or not worked out yet: a moment later, then */
    if (copy32(coef, next_coefs, sizeof coef) | copy32(&m, &next_m, sizeof m)) seam_new = 1;
    wt_now = wt_next; kit_now = kit_ready; kit_ready = 0xff;
}

VS_RARE void step_tick(void)
{
    struct vs_pattern *p;
    if (st.song_on && st.song_len && tick && (tick & 15u) == 0) {   /* song: a bar has ended */
        if (song_pos >= st.song_len) song_pos = 0;
        if (++song_bar >= st.song[song_pos].bars) {
            song_bar = 0;
            if (++song_pos >= st.song_len) {
                song_pos = 0;
                if (st.song_stop) { running = 0; return; }   /* the end */
            }
            pattern_pending = st.song[song_pos].pattern;
        }
    }
    if (pattern_pending != 0xff && (tick & 15u) == 0) {
        st.current = pattern_pending; pattern_pending = 0xff;
        kit_flip();
    }
    p = &st.pattern[st.current];
    unsigned b = tick & 15u, lane = 0;       /* the punch-in lane joins the held keys */
    for (unsigned e = 0; e < 3; ++e) lane |= (st.punch[st.current][e * 2 + (b >> 3)] >> (b & 7u) & 1u) << e;
    lane_now = lane | b << 4;
    dk_lane = (uint16_t)(dk_lane & ~(1u << b));
    if ((tick & 3u) == 0 && (m.dk_from == VS_DK_BEAT || (m.dk_from == VS_DK_AUTO && kick_idle > 4u * VS_SR)))
        { dk_lvl = K_Q24(0.9); dk_ph = Q24; dk_lane = (uint16_t)(dk_lane | 1u << b); }
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        unsigned len = p->length[t]; if (!len || len > VS_MAX_STEPS) len = 16;
        unsigned pos = (unsigned)(tick % len);
        pos_view[t] = (uint8_t)pos;
        bend_step[t] = t == VS_DRONE_T ? 0 : (int8_t)vs_bend_level(p->ext[t][pos]);
        if (t == VS_LEAD_T) scan_path_now = path_at(coef[t].path, pos, len);
        uint8_t s = p->steps[t][pos], x = p->ext[t][pos];
        if (skip_valid[t] && skip_tick[t] == tick) { skip_valid[t] = 0; continue; }
        if (!(s & VS_STEP_ON) || (st.mute >> t & 1u)) continue;
        int acc = (s & VS_STEP_ACCENT) != 0;
        unsigned vel = acc ? 127 : 96;
        int n = (int)((s >> 2) & 3u) + 1;
        if (lock_buf[t] >= 0 && lock_tick[t] == tick && lock_pat[t] == st.current)
            next_coef = &lock_coef[lock_buf[t]];
        voice_trigger(t, vel, acc, s >> 4, n > 1 ? 1u : (x & 31u) + 1u, x >> 5);
        struct vs_voice *v = &voice[t];
        if (n > 1) {
            v->ratchet_left = n - 1;
            v->ratchet_every = current_step_len / n;
            v->ratchet_count = v->ratchet_every;
            v->ratchet_vel = (int)vel;
            v->gate_left = v->ratchet_every * v->vc->gate / 256 + 1;
        } else v->ratchet_left = 0;
    }
}

/* STOP lets every note go and the tail ring out; STOP again empties it all */
VS_RARE void release_all(void)
{
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        struct vs_voice *v = &voice[t];
        v->ratchet_left = 0; if (v->gate_left > 1) v->gate_left = 1;
    }
    tail_cap = 1;
}
VS_RARE void silence_all(void)
{
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        struct vs_voice *v = &voice[t];
        v->amp = v->fenv = 0; v->astage = 0; v->ratchet_left = 0; v->gate_left = 0;
        v->ic1 = v->ic2 = v->dc_x = v->dc_y = 0;
    }
    zero32(ld_s, 4);
    for (unsigned i = 0; i < 2; ++i) dr_ic[i][0] = dr_ic[i][1] = dr_dcx[i] = dr_dcy[i] = 0;
    zero16(cho_buf, CHO_SIZE);
    for (unsigned k = 0; k < TK_LINES; ++k) {
        tk_lp_s[k] = tk_hp_s[k] = tk_dc[k] = 0;
        zero16(tk_buf[k], TK_SIZE);
    }
    for (unsigned k = 0; k < 3; ++k) zero16(tk_ap_buf[k], 284);
    zero16(sh_buf, SH_SIZE);
    sh_lp = sh_hp = tk_env = 0; tk_lim = Q24;
    zero32(tk_dn, 10); zero32(tk_ul, 5); zero32(tk_ur, 5);
    master_lp_l = master_lp_r = mdc_xl = mdc_yl = mdc_xr = mdc_yr = 0;
    fx_cho_left = fx_tk_left = master_left = 0;
}

VS_RARE void drain_ring(struct vs_ring *r)
{
    while (r->tail != r->head) {
        uint8_t i = r->tail;
        unsigned t = r->track[i], vel = r->vel[i], n = r->note[i];
        struct vs_voice *v = &voice[t];
        if (!vel) { if (v->midi == (int)(n & 127u) + 1 && v->gate_left > 1) { v->gate_left = 1; v->midi = 0; } }
        else {
            int ui = r == &ring_ui, held = ui ? (int)(hold_mask >> t & 1u) : 1;
            voice_trigger(t, vel, vel >= 120, n, held ? VS_LEN_HOLD + 1u : t == VS_DRONE_T ? 8u : 2u, 0);
            v->ratchet_left = 0; v->live = ui && held;
        }
        r->tail = (uint8_t)((i + 1) & 63);
    }
}

#define ENV_FLOOR 107374        /* 0.0001 in Q30 */

/* The voices render a run of up to SEG samples at a time into these buses;
 * the effects then go through the run. A run never crosses an event (a step
 * or a ratchet repeat). */
#define SEG 32u
VS_INLINE int32_t ramp(int32_t s, int32_t e, unsigned len)
{
    return len == SEG ? (e - s) / (int32_t)SEG : (e - s) / (int32_t)len;
}
static int32_t bus_l[SEG], bus_r[SEG], bus_cho[SEG], bus_vrb[SEG];
static int32_t xb[SEG], xc[SEG];                  /* a voice so far (the DRONE: its two sides) */
static int32_t act_peak[VS_TRACKS];

/* Saw and square with the corners rounded (polyBLEP), so high notes do not
 * alias. rinc = 2^47 / inc turns a phase into its share of a sample, Q15. */
VS_INLINE int32_t osc_saw(uint32_t ph, uint32_t inc, uint32_t rinc)
{
    int32_t s = (int32_t)ph >> 7;                           /* wraps at half a turn */
    uint32_t d = ph - 0x80000000u;                          /* since the wrap */
    if (d < inc) { int32_t x = (int32_t)(((uint64_t)d * rinc) >> 32); x = 32768 - x; s += (int32_t)(((uint32_t)x * (uint32_t)x) >> 6); }
    else if (0u - d <= inc) { int32_t x = (int32_t)(((uint64_t)(0u - d) * rinc) >> 32); x = 32768 - x; s -= (int32_t)(((uint32_t)x * (uint32_t)x) >> 6); }
    return s;
}
VS_INLINE uint32_t rinc_of(uint32_t inc) { return (uint32_t)(((int64_t)1 << 47) / (int64_t)(inc < 65536u ? 65536u : inc)); }

/* The envelopes over a run, sample by sample, and where the note stops */
VS_SHARED int env_run(unsigned t, struct vs_voice *v, const struct vs_coef *c, unsigned len)
{
    int as = v->astage, fs = v->fstage, gate_left = v->gate_left;
    int32_t amp = v->amp, fe = v->fenv;
    if (amp < ENV_FLOOR && as != 1 && !(as == 2 && c->a_sus)) { v->amp = 0; v->inc = v->astage ? v->inc : 0; return 0; }
    if (v->live) {                                          /* a held key: open until it lets go */
        if (!(hold_mask >> t & 1u)) { v->live = 0; if (gate_left > 1) gate_left = 1; }
    }
    const int32_t a_inc = c->a_inc, a_sus = c->a_sus, a_dec = c->a_dec, a_rel = c->a_rel;
    const int32_t f_inc = c->f_inc, f_sus = c->f_sus, f_dec = c->f_dec, f_rel = c->f_rel;
    for (unsigned k = 0; k < len; ++k) {
        if (gate_left > 0 && --gate_left == 0) as = fs = 3;
        if (as == 1) { if (amp >= Q30 - a_inc) { amp = Q30; as = 2; } else amp += a_inc; }
        else if (as == 2) amp = a_sus + MULQ(amp - a_sus, a_dec, 30);
        else amp = MULQ(amp, a_rel, 30);
        if (fs == 1) { if (fe >= Q30 - f_inc) { fe = Q30; fs = 2; } else fe += f_inc; }
        else if (fs == 2) fe = f_sus + MULQ(fe - f_sus, f_dec, 30);
        else fe = MULQ(fe, f_rel, 30);
    }
    if (c->s_dec) { int32_t e = v->senv; for (unsigned k = 0; k < len; ++k) e = MULQ(e, c->s_dec, 30); v->senv = e; }
    v->astage = as; v->fstage = fs; v->gate_left = gate_left;
    v->amp = amp; v->fenv = fe;
    if (amp > act_peak[t]) act_peak[t] = amp;
    return 1;
}

/* Where the cutoff is this run, as tan(pi f / rate), Q16 */
VS_SHARED int32_t cut_of(struct vs_voice *v, const struct vs_coef *c)
{
    int32_t ci = c->cut + v->fbump + (int32_t)(((int64_t)c->f_amt * v->fenv) >> 30) - MULQ(c->dk_cut, dk_e, 24);
    ci = clampi32(ci, 0, 127 << 16);
    v->cut_now += (ci - v->cut_now) >> 1;                   /* knobs and ducks do not zip */
    ci = v->cut_now;
    const unsigned j = (unsigned)ci >> 18; const int32_t g0 = (int32_t)syn_g[j];
    return g0 + (int32_t)(((int64_t)((int32_t)syn_g[j + 1] - g0) * ((ci >> 2) & 0xffff)) >> 16);
}
/* LEAD and DRONE: a state-variable filter (trapezoidal), over a run. f0, f1,
 * f2: how much of its input, band and low outputs come out; f1 and f0 of 0 is a
 * low-pass, 12 dB an octave. */
struct vs_filt { int32_t a1, a2, a3; };
VS_INLINE struct vs_filt filt_of(struct vs_voice *v, const struct vs_coef *c)
{
    const int64_t g = cut_of(v, c);
    /* 32 bits (it stays under 2^22): the FM-1 divides 64 by 32 in hardware, 64 by 64 with a routine in flash */
    const int32_t den = (int32_t)(65536 + ((g * (g + c->res_k)) >> 16));
    const int64_t q1 = ((int64_t)1 << 44) / den;
    struct vs_filt f;
    f.a1 = (int32_t)q1; f.a2 = (int32_t)((g * q1) >> 16); f.a3 = (int32_t)((g * f.a2) >> 16);
    return f;
}
VS_SHARED void filt_run(const struct vs_filt *f, const struct vs_coef *c, int32_t *b, unsigned n, int32_t *s1, int32_t *s2)
{
    const int32_t a1 = f->a1, a2 = f->a2, a3 = f->a3, f0 = c->f0, f1 = c->f1, f2 = c->f2, mode = f0 | f1;
    int32_t ic1 = *s1, ic2 = *s2;
    for (unsigned k = 0; k < n; ++k) {
        const int32_t x = b[k], v3 = x - ic2;
        const int32_t v1 = MULQ(a1, ic1, 28) + MULQ(a2, v3, 28);
        const int32_t v2 = ic2 + MULQ(a2, ic1, 28) + MULQ(a3, v3, 28);
        ic1 = clampi32(2 * v1 - ic1, -(6 << 24), 6 << 24);  /* resonance stays inside the numbers */
        ic2 = clampi32(2 * v2 - ic2, -(6 << 24), 6 << 24);
        b[k] = mode ? MULQ(x, f0, 16) + MULQ(v1, f1, 16) + MULQ(v2, f2, 16) : v2;
    }
    *s1 = ic1; *s2 = ic2;
}
/* BASS: a transistor ladder, 24 dB an octave: four one-pole stages in a loop
 * whose sum is squashed as the Model D's first pair does, so three loud
 * oscillators growl and RES sings instead of blowing up. The loop is solved
 * within the sample (no delay in the feedback), so it stays in tune; the
 * coefficients glide over the run, so a snappy envelope does not buzz. */
VS_SHARED void ladder_run(struct vs_voice *v, const struct vs_coef *c, int32_t *b, unsigned n)
{
    const int32_t t = cut_of(v, c), k4 = c->res_k;                                       /* Q16 */
    const int32_t g_e = (int32_t)(((int64_t)t << 24) / (65536 + t)), g2 = MULQ(g_e, g_e, 24);
    const int32_t i_e = (int32_t)(((int64_t)1 << 48) / (Q24 + MULQ(MULQ(g2, g2, 24), k4, 16)));
    if (!ld_g) { ld_g = g_e; ld_i = i_e; }
    const int32_t dg = ramp(ld_g, g_e, n), di = ramp(ld_i, i_e, n);
    const int32_t in = 65536 + (k4 >> 1);                   /* RES thins the lows, as it should, but only half as much */
    int32_t g = ld_g, i = ld_i, a = ld_s[0], d = ld_s[1], e = ld_s[2], f = ld_s[3];
    for (unsigned k = 0; k < n; ++k) {
        g += dg; i += di;
        int32_t s = f + MULQ(g, e + MULQ(g, d + MULQ(g, a, 24), 24), 24), w;
        s = MULQ(s, Q24 - g, 24);
        int32_t y = soft_i(MULQ(MULQ(b[k], in, 16) - MULQ(s, k4, 16), i, 24));
        w = MULQ(y - a, g, 24); y = w + a; a = y + w;
        w = MULQ(y - d, g, 24); y = w + d; d = y + w;
        w = MULQ(y - e, g, 24); y = w + e; e = y + w;
        w = MULQ(y - f, g, 24); y = w + f; f = y + w;
        b[k] = y;
    }
    ld_g = g_e; ld_i = i_e; ld_s[0] = a; ld_s[1] = d; ld_s[2] = e; ld_s[3] = f;
}
/* the low cut and the gain, over a run */
VS_SHARED void level_run(int32_t *b, unsigned n, int32_t *dcx, int32_t *dcy, int32_t lowcut, int32_t g_s, int32_t g_e)
{
    const int32_t dg = ramp(g_s, g_e, n), lc = Q30 - lowcut;
    int32_t x = *dcx, y = *dcy, g = g_s;
    for (unsigned k = 0; k < n; ++k) { const int32_t in = b[k]; y = in - x + MULQ(y, lc, 30); x = in; b[k] = MULQ(y, g, 24); g += dg; }
    *dcx = x; *dcy = y;
}
/* level x velocity x the duck, at the start and end of the run */
VS_INLINE void gains(const struct vs_voice *v, const struct vs_coef *c, int32_t *s, int32_t *e)
{
    const int32_t g = MULQ(c->level, v->gain, 24), d = MULQ(c->duck, m.dk_depth, 24);
    *s = MULQ(g, Q24 - MULQ(d, dk_s, 24), 24); *e = MULQ(g, Q24 - MULQ(d, dk_e, 24), 24);
}
/* What BASS and LEAD share: their amplitude and dirt, then their places in the mix */
VS_SHARED void amp_run(const struct vs_voice *v, const struct vs_coef *c, unsigned n, int32_t a_s)
{
    const int32_t da = ramp(a_s, v->amp, n);
    for (unsigned k = 0; k < n; ++k, a_s += da) xb[k] = MULQ(xb[k], a_s, 30);
    dirt_run(&c->d, xb, n, (int32_t)(((int64_t)c->d.drive_q16 * v->drive_boost) >> 16));
}
VS_SHARED void mono_out(struct vs_voice *v, const struct vs_coef *c, unsigned n)
{
    int32_t g_s, g_e; gains(v, c, &g_s, &g_e);
    level_run(xb, n, &v->dc_x, &v->dc_y, c->lowcut, MULQ(g_s, K_Q24(0.78), 24), MULQ(g_e, K_Q24(0.78), 24));
    const int32_t pl = c->pan_l, pr = c->pan_r, cho = c->cho, vrb = c->vrb;
    for (unsigned k = 0; k < n; ++k) {
        const int32_t x = xb[k];
        bus_l[k] += MULQ(x, pl, 24); bus_r[k] += MULQ(x, pr, 24); bus_cho[k] += MULQ(x, cho, 24); bus_vrb[k] += MULQ(x, vrb, 24);
    }
}

/* One of BASS's oscillators, added to xb. TRI, SHARK (half triangle, half saw), SAW, SQUARE, WIDE, NARROW */
VS_SHARED void vco_run(int w, uint32_t *phase, uint32_t inc, int32_t lvl, unsigned n)
{
    static const uint32_t width[3] VS_AUDIO_DATA = { 0x80000000u, 0x50000000u, 0x28000000u };
    const uint32_t rinc = rinc_of(inc), off = w > 2 ? width[w - 3] : 0;
    uint32_t ph = *phase;
    for (unsigned k = 0; k < n; ++k, ph += inc) {
        int32_t x = w ? osc_saw(ph, inc, rinc) : 0;
        if (w > 2) x = MULQ(x - osc_saw(ph + off, inc, rinc), K_Q24(0.7), 24);   /* two saws make a pulse */
        else if (w < 2) { const int32_t tri = 2 * iabs((int32_t)ph >> 7) - Q24; x = w ? (x + tri) >> 1 : tri; }
        xb[k] += MULQ(x, lvl, 24);
    }
    *phase = ph;
}
/* BASS: three oscillators that never line up, noise, the ladder, then the dirt */
VS_SHARED void bass_run(unsigned n)
{
    struct vs_voice *v = &voice[VS_BASS_T];
    const struct vs_coef *c = v->vc ? v->vc : &coef[VS_BASS_T];
    const int32_t a_s = v->amp;
    if (!env_run(VS_BASS_T, v, c, n)) return;
    const uint32_t pitch = pitch_run(VS_BASS_T, v, c);
    zero32(xb, n);
    v->wander += 11000u * n;                                /* they wander a cent or two, each its own way */
    for (unsigned k = 0; k < 3; ++k) {
        const int32_t lvl = k ? c->osc_mix[k] : Q24;
        uint32_t inc = k ? (uint32_t)(((uint64_t)pitch * c->osc_mul[k]) >> 16) : pitch;
        if (inc > 0x3fffffffu) inc = 0x3fffffffu;
        inc += (uint32_t)MULQ((int32_t)(inc >> 10), lut_sin(v->wander * (k + 1u) + (k << 30)), 24);
        if (lvl) vco_run(c->wave[k], &v->ph[k], inc, lvl >> 1, n);
    }
    if (c->noise) { uint32_t r = v->rng; for (unsigned k = 0; k < n; ++k) xb[k] += MULQ(white_s(&r), c->noise, 24); v->rng = r; }
    ladder_run(v, c, xb, n);
    amp_run(v, c, n, a_s);
    mono_out(v, c, n);
}

/* One read of LEAD's table, gliding from position p0 to p1 (Q16), added to xb */
VS_SHARED void wave_run(uint32_t *phase, uint32_t inc, int32_t p0, int32_t p1, int32_t lvl, unsigned n)
{
    unsigned sz = 0;                                        /* the size whose harmonics fit under half the sample rate */
    for (uint32_t q = inc; q > (1u << 25) && sz < 4u; q >>= 1) ++sz;
    const int16_t *t = &wt[wt_now][0][wt_at[sz]];
    const int32_t dp = ramp(p0, p1, n); const unsigned sh = WT_SH(sz);
    uint32_t ph = *phase;
    for (unsigned k = 0; k < n; ++k, ph += inc, p0 += dp) {
        const int32_t sg = (int32_t)ph >> 31;               /* the second half of the turn is the first, upside down and backwards */
        const uint32_t a = (ph ^ (uint32_t)sg) >> sh; const int32_t f = (int32_t)(a >> 10 & 0x3fffu), m2 = (p0 & 0xffff) >> 2;
        const int16_t *q = t + (p0 >> 16) * WT_LEN + (a >> 24), *r = q + WT_LEN;
        const int32_t x = q[0] * 1024 + (((q[1] - q[0]) * f) >> 4), y = r[0] * 1024 + (((r[1] - r[0]) * f) >> 4);
        const int32_t z = x + MULQ(y - x, m2, 14);
        xb[k] += MULQ((z ^ sg) - sg, lvl, 24);
    }
    *phase = ph;
}
/* LEAD: two reads of one wavetable. Where: POSITION, plus TRAVEL times how far
 * along the PATH this step is, plus the scan envelope of the note */
VS_SHARED void lead_run(unsigned n)
{
    struct vs_voice *v = &voice[VS_LEAD_T];
    const struct vs_coef *c = v->vc ? v->vc : &coef[VS_LEAD_T];
    const int32_t a_s = v->amp;
    if (!env_run(VS_LEAD_T, v, c, n)) return;
    const uint32_t pitch = pitch_run(VS_LEAD_T, v, c);
    int32_t to = c->pos + (running ? (c->travel * scan_path_now) >> 8 : 0) + MULQ(c->s_env, v->senv, 30);
    const int32_t from = scan_pos;
    to = clampi32(to, 0, WT_TOP);
    scan_pos = to = from + (iabs(to - from) < 8 ? 0 : (to - from) / 4);
    scan_view = (uint8_t)((uint32_t)to * 127u / (uint32_t)WT_TOP);
    zero32(xb, n);
    wave_run(&v->ph[0], pitch, from, to, K_Q24(0.7), n);
    if (c->osc_mix[2]) {
        uint32_t inc = (uint32_t)(((uint64_t)pitch * c->osc_mul[2]) >> 16);
        wave_run(&v->ph[1], inc, clampi32(from + c->pos2, 0, WT_TOP), clampi32(to + c->pos2, 0, WT_TOP), MULQ(c->osc_mix[2], K_Q24(0.7), 24), n);
    }
    amp_run(v, c, n, a_s);
    const struct vs_filt f = filt_of(v, c);
    filt_run(&f, c, xb, n, &v->ic1, &v->ic2);
    mono_out(v, c, n);
}

/* DRONE: four FM layers stacked on the note, each drifting on its own, wide */
VS_SHARED void drone_run(unsigned n)
{
    struct vs_voice *v = &voice[VS_DRONE_T];
    const struct vs_coef *c = v->vc ? v->vc : &coef[VS_DRONE_T];
    const int32_t a_s = v->amp;
    if (!env_run(VS_DRONE_T, v, c, n)) return;
    const uint32_t pitch = pitch_run(VS_DRONE_T, v, c);
    zero32(xb, n); zero32(xc, n);
    const int32_t me = MULQ(c->index, (v->senv >> 7) + (Q24 >> 1), 24);   /* a brighter start, then held */
    for (unsigned l = 0; l < 4; ++l) {
        struct vs_layer *y = &lay[l];
        y->mot += c->mot_inc[l] * n; y->drift += c->drift_inc[l] * n;
        const int32_t mo = lut_sin(y->mot), dr = lut_sin(y->drift) + (lut_sin(y->drift * 3u + (l << 29)) >> 1);
        /* pitch: the stack, then DRIFT, up to about +-25 cents */
        uint32_t mul = v->shape ? (uint32_t)(((uint64_t)c->lay_mul[l] * shape_ram[v->shape][l]) >> 16) : c->lay_mul[l];
        if (v->shape) mul = (uint32_t)(((uint64_t)mul * c->lay_unstack[l]) >> 16);
        uint32_t inc = (uint32_t)(((uint64_t)pitch * mul) >> 16);
        inc += (uint32_t)MULQ((int32_t)(inc >> 6), MULQ(dr, c->drift, 24), 24);
        /* brightness and loudness breathe with MOTION */
        const int32_t idx = MULQ(me, Q24 + MULQ(mo, c->mot, 24), 24);
        const int32_t lv = MULQ(K_Q24(0.42), Q24 - (MULQ(Q24 + mo, c->mot, 24) >> 2), 24);
        /* its place: layers alternate sides by SPREAD, and SWAY rocks them */
        int32_t pan = MULQ(l & 1 ? c->wide : -c->wide, l < 2 ? K_Q24(0.45) : K_Q24(0.95), 24) + MULQ(lut_sin(y->mot * 2u + (l << 30)), c->sway, 24);
        pan = clampi32(pan, -Q24, Q24);
        const int32_t gl = MULQ(lv, (Q24 - pan) >> 1, 23), gr = MULQ(lv, (Q24 + pan) >> 1, 23);
        const int32_t dgl = ramp(y->gl, gl, n), dgr = ramp(y->gr, gr, n), di = ramp(y->idx, idx, n);
        const uint32_t ms = (uint32_t)(((uint64_t)inc * c->ratio_q16) >> 16);
        const int32_t fdbk = c->fdbk;
        uint32_t car = y->car, mod = y->mod; int32_t fb = y->fb, a = y->gl, b = y->gr, ik = y->idx;
        for (unsigned k = 0; k < n; ++k) {
            fb = lut_sin(mod + ((uint32_t)MULQ(fb, fdbk, 24) << 8)); mod += ms;
            int32_t x = lut_sin(car + ((uint32_t)MULQ(fb, ik, 24) << 8)); car += inc;
            xb[k] += MULQ(x, a, 24); xc[k] += MULQ(x, b, 24);
            a += dgl; b += dgr; ik += di;
        }
        y->car = car; y->mod = mod; y->fb = fb; y->gl = gl; y->gr = gr; y->idx = idx;
    }
    if (c->breath) {                                        /* BREATH: air, swelling with the first layer's MOTION */
        const int32_t br = MULQ(c->breath, (Q24 + lut_sin(lay[0].mot)) >> 1, 24);
        int32_t nz = dr_nz; uint32_t rng = v->rng;
        for (unsigned k = 0; k < n; ++k) { nz += (white_s(&rng) - nz) >> 2; int32_t z = MULQ(nz, br, 24); xb[k] += z; xc[k] -= z; }
        dr_nz = nz; v->rng = rng;
    }
    {   const int32_t da = ramp(a_s, v->amp, n); int32_t ak = a_s;
        for (unsigned k = 0; k < n; ++k, ak += da) { xb[k] = MULQ(xb[k], ak, 30); xc[k] = MULQ(xc[k], ak, 30); } }
    if (c->d.mix) {
        const int32_t dg = (int32_t)(((int64_t)c->d.drive_q16 * v->drive_boost) >> 16);
        dirt_run(&c->d, xb, n, dg); dirt_run(&c->d, xc, n, dg);
    }
    const struct vs_filt f = filt_of(v, c);
    int32_t g_s, g_e; gains(v, c, &g_s, &g_e);
    const int32_t pl = c->pan_l, pr = c->pan_r, k7 = K_Q24(0.75);
    filt_run(&f, c, xb, n, &dr_ic[0][0], &dr_ic[0][1]); filt_run(&f, c, xc, n, &dr_ic[1][0], &dr_ic[1][1]);
    level_run(xb, n, &dr_dcx[0], &dr_dcy[0], c->lowcut, MULQ(MULQ(g_s, pl, 24), k7, 24), MULQ(MULQ(g_e, pl, 24), k7, 24));
    level_run(xc, n, &dr_dcx[1], &dr_dcy[1], c->lowcut, MULQ(MULQ(g_s, pr, 24), k7, 24), MULQ(MULQ(g_e, pr, 24), k7, 24));
    const int32_t cho = c->cho >> 1, vrb = c->vrb >> 1;
    for (unsigned k = 0; k < n; ++k) {
        bus_l[k] += xb[k]; bus_r[k] += xc[k];
        const int32_t mono = xb[k] + xc[k];
        bus_cho[k] += MULQ(mono, cho, 24); bus_vrb[k] += MULQ(mono, vrb, 24);
    }
}

/* Samples (1..max) until the next event: a step or a ratchet. 0: due now. */
VS_INLINE unsigned run_length(unsigned max)
{
    unsigned len = max;
    if (running) {
        if (countdown <= 1) return 0;
        if ((unsigned)countdown - 1u < len) len = (unsigned)countdown - 1u;
    }
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        const struct vs_voice *v = &voice[t];
        if (v->ratchet_left > 0) {
            if (v->ratchet_count <= 1) return 0;
            if ((unsigned)v->ratchet_count - 1u < len) len = (unsigned)v->ratchet_count - 1u;
        }
    }
    return len;
}

/* Between the full rate and the TANK's half: an 11-tap half-band filter. The
 * midpoint of the six samples around it, h[0], h[s], .. h[5 s]: h[2 s], h[3 s]
 * are the nearest. Keeps what is over 11 kHz from folding into the tail. */
VS_INLINE int32_t half_mid(const int32_t *h, unsigned s)
{
    return MULQ(h[2 * s] + h[3 * s], 150 << 16, 24) - MULQ(h[s] + h[4 * s], 25 << 16, 24) + MULQ(h[0] + h[5 * s], 3 << 16, 24);
}
/* The TANK over a run: bus_vrb in, its two sides added to the mix. */
VS_SHARED void tank_run(unsigned len, unsigned perf)
{
    static int32_t tv[TK_LINES][SEG / 2 + 1], tin[SEG / 2 + 1], tlh[SEG / 2 + 6], trh[SEG / 2 + 6], dn[SEG + 10];
    int32_t *const tl = tlh + 5, *const tr = trh + 5;       /* after the five before them */
    static int8_t sg[TK_LINES] = { 1, 1, -1, 1, 1, -1, -1, -1 };
    unsigned any = 0;
    for (unsigned i = 0; i < len; ++i) any |= bus_vrb[i] != 0;
    if (any) fx_tk_left = 4 * VS_SR / 10;
    if (fx_tk_left <= 0) return;
    fx_tk_left -= (int)len;
    const int frozen = (perf & VS_PERF_ENTOMB) != 0;
    /* half the rate, filtered on the way. ENTOMB shuts the lid. */
    const int ph0 = tk_phase; unsigned nh = 0;
    {   int ph = ph0; int32_t g = tk_in_g;
        for (unsigned i = 0; i < 10; ++i) dn[i] = tk_dn[i];
        const int32_t dg = ramp(g, frozen ? 0 : Q24, SEG);
        for (unsigned i = 0; i < len; ++i) {
            dn[10 + i] = MULQ(bus_vrb[i], g, 24) >> 1; g = clampi32(g + dg, 0, Q24);
            if (ph) tin[nh++] = dn[5 + i] + half_mid(dn + i, 2);
            ph ^= 1;
        }
        for (unsigned i = 0; i < 10; ++i) tk_dn[i] = dn[len + i];
        tk_phase = ph; tk_in_g = g; }
    if (nh) {
        for (unsigned a = 0; a < 3; ++a) {                  /* diffusion, as much as DENSE asks for */
            int16_t *b = tk_ap_buf[a]; const unsigned n = tk_ap_len[a]; unsigned p = tk_ap_i[a]; const int32_t g = m.tk_ap;
            for (unsigned k = 0; k < nh; ++k) {
                int32_t d = (int32_t)b[p] * 2048, w = tin[k] + MULQ(d, g, 24);
                b[p] = (int16_t)clampi32(shr_tz(w, 11), -32767, 32767);
                tin[k] = d - MULQ(w, g, 24);
                if (++p >= n) p = 0;
            }
            tk_ap_i[a] = p;
        }
        int32_t drive = m.tk_drive, make = m.tk_make, sink = m.tk_sink, mod = m.tk_mod; int rise = m.tk_rise;
        if (perf & VS_PERF_DROWN) { drive += drive >> 1; make -= make / 3; }
        if (perf & VS_PERF_BLOOM) mod += 700;
        if (perf & VS_PERF_DESCENT) { sink = K_Q24(0.62); rise = 0; }
        if (frozen) sink = 0;
        tk_lfo_ph += m.tk_lfo * nh;
        zero32(tl, nh); zero32(tr, nh);
        int32_t peak = 0;
        for (unsigned l = 0; l < TK_LINES; ++l) {
            int16_t *b = tk_buf[l]; int32_t *o = tv[l];
            /* TIME moves the read head at a tape's pace; WANDER leans on it */
            int32_t rd = tk_cur[l], to;
            if (frozen) to = rd & ~255;
            else {
                int32_t goal = m.tk_len[l] + (mod ? MULQ(mod, (Q24 + lut_sin(tk_lfo_ph * (1u + (l & 1u)) + (l << 29))) >> 1, 24) : 0);
                if (goal > (int32_t)((TK_SIZE - 20u) << 8)) goal = (int32_t)((TK_SIZE - 20u) << 8);
                int32_t d = goal - rd; d = iabs(d) > 64 ? d >> 5 : d;
                to = rd + clampi32(d, -(int32_t)nh * 128, (int32_t)nh * 128);
            }
            const int32_t dr = (to - rd) / (int32_t)nh;
            /* its gain: glides, and past 100% only while something feeds it */
            int32_t g = m.tk_g[l];
            if (perf & VS_PERF_BLOOM && g < K_Q24(1.045)) g = K_Q24(1.045);
            if (perf & VS_PERF_DESCENT && g < K_Q24(0.96)) g = K_Q24(0.96);
            if (tail_cap && g > K_Q24(0.96)) g = K_Q24(0.96);
            if (frozen) g = Q24;
            const int32_t gn = tk_gn[l] + ((g - tk_gn[l]) >> 3); tk_gn[l] = iabs(g - gn) < 16 ? g : gn;
            for (unsigned k = 0; k < nh; ++k, rd += dr) {
                int32_t rp = (int32_t)((tk_w + k) << 8) - rd;
                if (rp < 0) rp += (int32_t)(TK_SIZE << 8);
                unsigned i0 = (unsigned)rp >> 8, i1 = i0 + 1u; int32_t f = rp & 255;
                if (i0 >= TK_SIZE) i0 -= TK_SIZE;
                if (i1 >= TK_SIZE) i1 -= TK_SIZE;
                int32_t a = b[i0], y = (a * 256 + (b[i1] - a) * f) * 8;
                o[k] = y;
            }
            tk_cur[l] = to;
            if (!frozen) {
                int32_t lp = tk_lp_s[l], hp = tk_hp_s[l], dc = tk_dc[l]; const int32_t kl = m.tk_lp, kh = m.tk_hp;
                for (unsigned k = 0; k < nh; ++k) {
                    int32_t y;
                    lp += MULQ(o[k] - lp, kl, 24); y = lp;
                    if (kh) { hp += MULQ(y - hp, kh, 24); y -= hp; }
                    dc += (y - dc) >> 9; o[k] = y - dc;
                }
                tk_lp_s[l] = lp; tk_hp_s[l] = hp; tk_dc[l] = dc;
                /* the NODE: the overdrive in the loop. Every pass goes through it again. */
                const int node = m.tk_node;
                if (node == VS_NODE_GRIT) for (unsigned k = 0; k < nh; ++k) o[k] = MULQ(soft_i(MULQ(clampi32(o[k], -(4 << 24), 4 << 24), drive, 16)), make, 24);
                else if (node == VS_NODE_FOLD) for (unsigned k = 0; k < nh; ++k) {
                    uint32_t u = ((uint32_t)MULQ(clampi32(o[k], -(4 << 24), 4 << 24), drive, 16) + (1u << 24)) & ((1u << 26) - 1u);
                    o[k] = MULQ(u < (2u << 24) ? (int32_t)u - (1 << 24) : (3 << 24) - (int32_t)u, make, 24);
                }
                else if (node == VS_NODE_RUST) for (unsigned k = 0; k < nh; ++k) {   /* lopsided, and it crackles as it dies */
                    int32_t y = MULQ(clampi32(o[k], -(4 << 24), 4 << 24), drive, 16);
                    y = y > 0 ? soft_i(y + (y >> 1)) : soft_i(y >> 1);
                    o[k] = MULQ(y & ~0x3ffff, make, 24);
                }
            }
            int32_t *side = l & 1 ? tr : tl; const int s = sg[l];
            for (unsigned k = 0; k < nh; ++k) { side[k] += s > 0 ? o[k] >> 1 : -(o[k] >> 1); int32_t a = iabs(o[k]); if (a > peak) peak = a; }
        }
        /* a limiter over the whole tank keeps REGEN past 100% in bounds */
        tk_env = peak > tk_env ? peak : tk_env + ((peak - tk_env) >> 7);
        const int32_t thr = K_Q24(0.8), lim = tk_env > thr ? (int32_t)(((int64_t)thr << 24) / tk_env) : Q24;
        int32_t lk = tk_lim; const int32_t dl = (lim - lk) / (int32_t)nh; tk_lim = lim;
        if (tk_env > tank_hold) tank_hold = tk_env;
        /* DENSE mixes the lines: three rounds of rotations, which neither add nor lose energy */
        {   const int32_t cc = m.tk_c, ss = m.tk_s;
            if (ss) for (unsigned h = 1; h < TK_LINES; h <<= 1)
                for (unsigned i = 0; i < TK_LINES; ++i) if (!(i & h)) {
                    int32_t *p = tv[i], *q = tv[i + h];
                    for (unsigned k = 0; k < nh; ++k) { int32_t a = p[k], c = q[k]; p[k] = MULQ(a, cc, 24) + MULQ(c, ss, 24); q[k] = MULQ(c, cc, 24) - MULQ(a, ss, 24); }
                } }
        /* SINK: the tail's own sound, an octave down (or up), fed back in: each pass falls further */
        sh_amt += (sink - sh_amt) >> 4;
        if (sh_amt > 4096) {
            const uint32_t di = rise ? 0u - 4771858u : 2385929u;     /* a 900-sample window */
            int32_t lp = sh_lp, hp = sh_hp;
            for (unsigned k = 0; k < nh; ++k) {
                sh_buf[sh_w] = (int16_t)clampi32((tl[k] + tr[k]) >> 12, -32767, 32767);
                sh_ph += di;
                int32_t w = (Q24 - lut_sin(sh_ph + (1u << 30))) >> 1, x = 0;
                for (unsigned q = 0; q < 2; ++q) {
                    uint32_t d = (uint32_t)(((uint64_t)(sh_ph + (q << 31)) * 900u) >> 24) + 512u;   /* Q8 */
                    uint32_t rp = (sh_w << 8) + (SH_SIZE << 8) - d; int32_t f = (int32_t)(rp & 255u);
                    int32_t a = sh_buf[(rp >> 8) & (SH_SIZE - 1u)], c = sh_buf[((rp >> 8) + 1u) & (SH_SIZE - 1u)];
                    x += MULQ((a * 256 + (c - a) * f) * 16, q ? Q24 - w : w, 24);
                }
                sh_w = (sh_w + 1u) & (SH_SIZE - 1u);
                lp += (x - lp) >> (rise ? 1 : 2); hp += (lp - hp) >> 7;
                tin[k] += MULQ(lp - hp, sh_amt, 24);
            }
            sh_lp = lp; sh_hp = hp;
        }
        for (unsigned l = 0; l < TK_LINES; ++l) {
            int16_t *b = tk_buf[l]; const int32_t *o = tv[l]; const int s = sg[l]; unsigned w = tk_w; int32_t g = MULQ(lk, tk_gn[l], 24);
            const int32_t dg = MULQ(dl, tk_gn[l], 24);
            for (unsigned k = 0; k < nh; ++k, g += dg) {
                int32_t x = frozen ? o[k] : MULQ(o[k], g, 24);
                x += s > 0 ? tin[k] >> 1 : -(tin[k] >> 1);
                /* toward zero, so tails die; to the nearest under ENTOMB, so they do not */
                b[w] = (int16_t)clampi32(frozen ? (x + 1024) >> 11 : shr_tz(x, 11), -32767, 32767);
                if (++w >= TK_SIZE) w = 0;
            }
        }
        tk_w += nh; if (tk_w >= TK_SIZE) tk_w -= TK_SIZE;
    }
    /* back to the full rate, ducked, into the mix */
    const int32_t ret = frozen ? tk_out : (tk_out += (m.tk_ret - tk_out) >> 4);
    const int32_t rs = MULQ(ret, Q24 - MULQ(MULQ(m.dk_tank, m.dk_depth, 24), dk_s, 24), 24);
    const int32_t re = MULQ(ret, Q24 - MULQ(MULQ(m.dk_tank, m.dk_depth, 24), dk_e, 24), 24), dg = ramp(rs, re, len);
    int32_t g = rs; int ph = ph0; unsigned q = 0, loud = 0;
    for (unsigned i = 0; i < 5; ++i) { tlh[i] = tk_ul[i]; trh[i] = tk_ur[i]; }
    for (unsigned i = 0; i < len; ++i, g += dg) {
        int32_t l, r;
        if (ph) { l = half_mid(tlh + q, 1); r = half_mid(trh + q, 1); ++q; }
        else { l = tlh[q + 2]; r = trh[q + 2]; }
        ph ^= 1;
        loud |= iabs(l) > QUIET || iabs(r) > QUIET;
        bus_l[i] += MULQ(l, g, 24); bus_r[i] += MULQ(r, g, 24);
    }
    for (unsigned i = 0; i < 5; ++i) { tk_ul[i] = tlh[nh + i]; tk_ur[i] = trh[nh + i]; }
    if (loud) fx_tk_left = 4 * VS_SR / 10;
}

VS_SHARED void fx_run(int32_t *out, unsigned len, unsigned perf)
{
    /* DROWN: the whole mix goes under. The dry sound sinks away as it does. */
    {   const int32_t to = perf & VS_PERF_DROWN ? Q24 : 0;
        if (to || drown) {
            int32_t d = drown; const int32_t dd = to ? Q24 / 2048 : -(Q24 / 4096);
            for (unsigned i = 0; i < len; ++i) {
                d = clampi32(d + dd, 0, Q24);
                bus_vrb[i] += MULQ((bus_l[i] >> 1) + (bus_r[i] >> 1), d, 24);
                const int32_t g = Q24 - MULQ(d, K_Q24(0.8), 24);
                bus_l[i] = MULQ(bus_l[i], g, 24); bus_r[i] = MULQ(bus_r[i], g, 24);
            }
            drown = d;
        } }
    /* chorus: three taps, a third of a turn apart: left, middle, right */
    {   unsigned any = 0;
        for (unsigned i = 0; i < len; ++i) any |= bus_cho[i] != 0;
        if (any) fx_cho_left = 2 * (int)CHO_SIZE;
        if (fx_cho_left > 0) {
            fx_cho_left -= (int)len;
            static uint32_t dn[3];                          /* the taps' distances, Q16: straight lines over a run */
            uint32_t de[3]; int32_t sd[3];
            cho_lfo += m.ch_rate * len;
            for (unsigned k = 0; k < 3; ++k) {
                int32_t s = lut_sin(cho_lfo + k * 1431655765u) + (lut_sin(cho_lfo * 3u + k * 954437177u) >> 2);
                de[k] = ((260u + k * 61u) << 16) + (uint32_t)MULQ(m.ch_depth_q16, (Q24 + MULQ(s, K_Q24(0.8), 24)) >> 1, 24);
                if (!dn[k]) dn[k] = de[k];
                sd[k] = (int32_t)(de[k] - dn[k]) / (int32_t)len;
            }
            const int32_t w = m.ch_width * 66052, far = (Q24 >> 1) - w, ret = m.ch_ret;   /* WIDTH 0: all in the middle */
            for (unsigned i = 0; i < len; ++i) {
                cho_buf[cho_w] = (int16_t)clampi32(bus_cho[i] >> 11, -32767, 32767);
                int32_t y[3];
                for (unsigned k = 0; k < 3; ++k) {
                    uint32_t rp = ((cho_w + CHO_SIZE) << 16) - dn[k]; dn[k] += (uint32_t)sd[k];
                    int32_t f = (int32_t)(rp & 0xffffu) >> 2, a = cho_buf[(rp >> 16) & (CHO_SIZE - 1u)], b = cho_buf[((rp >> 16) + 1u) & (CHO_SIZE - 1u)];
                    y[k] = (a * 2048 + (((b - a) * f) >> 3));
                }
                cho_w = (cho_w + 1u) & (CHO_SIZE - 1u);
                const int32_t mid = y[1] >> 1;
                bus_l[i] += MULQ(mid + MULQ(y[0], (Q24 >> 1) + w, 24) + MULQ(y[2], far, 24), ret, 24);
                bus_r[i] += MULQ(mid + MULQ(y[2], (Q24 >> 1) + w, 24) + MULQ(y[0], far, 24), ret, 24);
            }
            for (unsigned k = 0; k < 3; ++k) dn[k] = de[k];
        } }
    tank_run(len, perf);
    /* master: a little dirt, TONE, OUT, a soft ceiling */
    unsigned any = 0;
    for (unsigned i = 0; i < len; ++i) any |= (bus_l[i] | bus_r[i]) != 0;
    if (any) master_left = 8192;
    if (master_left <= 0) { zero32(out, 2 * len); return; }
    master_left -= (int)len;
    if (m.d.mix) { dirt_run(&m.d, bus_l, len, m.d.drive_q16); dirt_run(&m.d, bus_r, len, m.d.drive_q16); }
    if (seam_new) { master_lp_l = bus_l[0]; master_lp_r = bus_r[0]; }   /* another pattern's sound: seam_run joins them, all of it at once */
    for (unsigned i = 0; i < len; ++i) {
        master_lp_l += MULQ(bus_l[i] - master_lp_l, m.tone, 30);
        master_lp_r += MULQ(bus_r[i] - master_lp_r, m.tone, 30);
        int32_t L = master_lp_l, R = master_lp_r;
        int32_t yl = L - mdc_xl + MULQ(mdc_yl, K_Q30(0.9995), 30); mdc_xl = L; mdc_yl = yl;
        int32_t yr = R - mdc_xr + MULQ(mdc_yr, K_Q30(0.9995), 30); mdc_xr = R; mdc_yr = yr;
        L = soft_i(MULQ(yl, m.out, 24)); R = soft_i(MULQ(yr, m.out, 24));
        out[2 * i]     = MULQ(L, 8200000, 24);
        out[2 * i + 1] = MULQ(R, 8200000, 24);
        int32_t pk = iabs(L) > iabs(R) ? iabs(L) : iabs(R);
        peak_hold = pk > peak_hold ? pk : MULQ(peak_hold, K_Q30(0.9999), 30);
    }
}

/* the duck envelope over a run, and what CUdGEL's hits do to it */
VS_RARE void duck_run(unsigned len)
{
    for (unsigned t = 0; t < 8; ++t) if (dk_cnt[t] != dk_was[t]) {
        dk_was[t] = dk_cnt[t];
        if (!t) kick_idle = 0;
        if (m.dk_from == VS_DK_ANY || (m.dk_from == VS_DK_AUTO && !t) || m.dk_from == VS_DK_TRACK + (int)t) duck_go((int32_t)dk_vel[t] * 132104);
    }
    dk_s = dk_e;
    int32_t e = 0;
    if (dk_ph > 0) { e = MULQ(dk_lvl, MULQ(dk_ph, dk_ph, 24), 24); dk_ph -= m.dk_inc * (int32_t)len; if (dk_ph < 0) dk_ph = 0; }
    dk_e = e > dk_e ? dk_e + ((e - dk_e) * 3 >> 2) : e;     /* down in a couple of ms: no click */
}

VS_AUDIO_CODE void vs_render(int32_t *out, unsigned frames)
{
    /* transport */
    int rq = run_request;
    if (rq >= 0) {
        run_request = -1;
        if (rq && !running) {
            running = 1; tick = 0; countdown = 0; dk_lane = 0; clk_p = 0;
            if (st.song_on && st.song_len) {                /* song: from its start point */
                song_pos = song_from < st.song_len ? song_from : 0; song_bar = 0;
                st.current = (uint8_t)(st.song[song_pos].pattern % VS_PATTERNS); pattern_pending = 0xff;
            }
        }
        else if (!rq && running) { running = 0; release_all(); }
        else if (!rq) silence_all();   /* STOP while stopped: empty the tank */
    }
    kit_flip();
    if (running || ring_ui.tail != ring_ui.head || ring_midi.tail != ring_midi.head) tail_cap = 0;
    drain_ring(&ring_ui);
    drain_ring(&ring_midi);
    clock_follow(frames);
    if (running && clk_idle < VS_SR / 2) {                  /* pulses within half a second: the step due is on their line */
        int32_t k = (int32_t)(tick * 6u - (clk_seen - clk_base));   /* pulses from the next one to the step */
        if (!tick && !k) countdown = (int)frames + 1;       /* PLAY waits for the first */
        else {
            if (k > 48 || k < -48) { clk_base += (uint32_t)-k; k = 0; }   /* a clock with no Start: from here */
            countdown = 1 + ((int32_t)(clk_due - clk_now + clk_len * (uint32_t)k) >> 8)
                      + ((tick & 1u) ? (int)(((m.step_q8 >> 8) * (uint32_t)m.swing_q16) >> 16) : 0);
            if (countdown < 1) countdown = 1;
        }
    }
    if (link_seq != link_seen_seq) { link_seen_seq = link_seq; link_idle = 0; } else if (link_idle < (1u << 30)) link_idle += frames;
    if (kick_idle < (1u << 30)) kick_idle += frames;
    if (link_idle > 2u * VS_SR) link_mask = 0;              /* the cable is gone: so are its held moves */
    const unsigned perf = perf_mask | link_mask | (running ? lane_now & 7u : 0u);
    for (unsigned t = 0; t < VS_TRACKS; ++t) act_peak[t] = 0;

    for (unsigned n = 0; n < frames; ) {
        unsigned len = run_length(frames - n < SEG ? frames - n : SEG);
        if (len) { if (running) countdown -= (int)len; }
        else {
            len = 1;                                        /* an event is due on this sample */
            if (running) {
                if (--countdown <= 0) {
                    int odd = (int)(tick & 1u);
                    int64_t sw = 65536 + (odd ? -m.swing_q16 : m.swing_q16);
                    current_step_len = (int)(((int64_t)m.step_q8 * sw) >> 24);
                    if (current_step_len < 32) current_step_len = 32;
                    countdown = current_step_len;
                    step_tick();
                    ++tick;
                }
            }
        }
        zero32(bus_l, len); zero32(bus_r, len); zero32(bus_cho, len); zero32(bus_vrb, len);
        duck_run(len);
        for (unsigned t = 0; t < VS_TRACKS; ++t) {
            struct vs_voice *v = &voice[t];
            if (v->ratchet_left > 0 && (v->ratchet_count -= (int)len) <= 0) {
                int left = v->ratchet_left - 1, every = v->ratchet_every, vel = v->ratchet_vel;
                next_coef = v->vc;                          /* rolls keep the step's locks */
                voice_trigger(t, (unsigned)vel, 0, (unsigned)v->note, 1, v->shape);
                v->ratchet_left = left; v->ratchet_count = every; v->gate_left = every * v->vc->gate / 256 + 1;
            }
            bend_run(t, len);
            if (t == VS_DRONE_T) drone_run(len); else if (t == VS_LEAD_T) lead_run(len); else bass_run(len);
        }
        fx_run(out + 2 * n, len, perf);
        seam_run(out + 2 * n, len);
        n += len;
    }
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        int32_t a = act_peak[t] >> 22;                      /* Q30 -> 0..256 */
        activity[t] = (uint8_t)(a > 255 ? 255 : a);
    }
    int32_t pv = peak_hold >> 16; peak_view = (uint8_t)(pv > 255 ? 255 : pv);
    pv = tank_hold >> 16; tank_view = (uint8_t)(pv > 255 ? 255 : pv); tank_hold -= tank_hold >> 5;
    dk_view = (uint8_t)(MULQ(dk_e, m.dk_depth, 24) >> 16 > 255 ? 255 : MULQ(dk_e, m.dk_depth, 24) >> 16);
}

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */
/* The display curves: round(base * 2^(oct * v / 127)), oct in 1/4096 octaves
 * (PDEC 1-512 ms, DECAY 2-4096 ms, CHRATE 0.05-4.85 Hz). Linear between the
 * semitones of semi_q15: within a millisecond of the exact curve. */
#define disp_decay_ms(v) exp_up(v, 2, 11 * 4096)
#define disp_chrate_c(v) exp_up(v, 5, 27033)

VS_CTRL static void put_int(char *o, int v)
{
    char tmp[8]; int n = 0, neg = v < 0; unsigned u = (unsigned)(neg ? -v : v);
    do { tmp[n++] = (char)('0' + u % 10); u /= 10; } while (u && n < 6);
    int k = 0; if (neg) o[k++] = '-';
    while (n) o[k++] = tmp[--n];
    o[k] = 0;
}
VS_CTRL static void put_str(char *o, const char *s) { int i = 0; while (s[i] && i < 7) { o[i] = s[i]; ++i; } o[i] = 0; }
VS_CTRL static void put_suffix(char *o, int v, const char *suf)
{
    put_int(o, v); int i = 0; while (o[i]) ++i;
    for (int k = 0; suf[k] && i < 7; ++k) o[i++] = suf[k];
    o[i] = 0;
}
VS_CTRL static void put_ms(char *o, int ms)
{
    if (ms < 1000) { put_suffix(o, ms, "MS"); return; }
    int ds = (ms + 50) / 100;
    put_int(o, ds / 10); int i = 0; while (o[i]) ++i;
    o[i++] = '.'; o[i++] = (char)('0' + ds % 10); o[i++] = 'S'; o[i] = 0;
}

VS_CTRL const char *vs_param_name(unsigned p) { return p < VS_NPARAM ? param_names[p] : ""; }
VS_CTRL const char *vs_mparam_name(unsigned p) { return p < VS_NMPARAM ? mparam_names[p] : ""; }
VS_CTRL const char *vs_shape_name(unsigned s) { return shape_text[s % VS_SHAPES]; }
VS_CTRL const int8_t *vs_shape_semis(unsigned s) { return shape_semi[s % VS_SHAPES]; }
VS_CTRL const char *vs_sound_page(unsigned t, unsigned page)
{
    static const char *const pages[9 + 6] = { "OSC 1", "OSC 2", "OSC 3", "FILTER", "F.ENV", "AMP", "DIRT", "SEND", "OUT",
                                              "TABLE", "SCAN", "OSC 2", "STACK", "FM", "MOTION" };
    return page >= 9 ? 0 : pages[page < 3 && t ? 6 + t * 3 + page : page];
}
VS_CTRL const char *vs_param_label(unsigned t, unsigned p)
{
    static const char *const other[24] = {
        "TABLE", "TUNE", "POSITION", "GLIDE", "PATH", "TRAVEL", "ENV>POS", "ENV TIME", "OFFSET", "PITCH 2", "FINE 2", "LEVEL 2",
        "SHAPE", "TUNE", "SPREAD", "GLIDE", "RATIO", "INDEX", "DRIFT", "FDBK", "RATE", "DEPTH", "BREATH", "SWAY" };
    if (t && t < VS_TRACKS && p < 12) return other[(t - 1u) * 12 + p];
    if (t == VS_LEAD_T && p == VS_DUCKCUT) return "TYPE";
    return vs_param_name(p);
}
static const char *const vco_text[VS_VCOS] = { "TRI", "SHARK", "SAW", "SQUARE", "WIDE", "NARROW" };
static const char *const path_text[VS_PATHS] = { "RISE", "BOUNCE", "BEAT", "ZIGZAG", "RANDOM" };
static const char *const ftype_text[VS_FTYPES] = { "LOW", "BAND", "HIGH", "NOTCH", "PEAK" };
VS_CTRL const char *vs_track_name(unsigned t) { return t < VS_TRACKS ? track_names[t] : ""; }
VS_CTRL void vs_param_format(unsigned t, unsigned p, char out[8]) { vs_value_format(t, p, st.param[t][p], out); }
VS_CTRL static void put_pct(char *o, int v) { put_suffix(o, (v * 100 + 63) / 127, "%"); }
VS_CTRL static void put_signed(char *o, int v) { if (v > 0) *o++ = '+'; put_int(o, v); }
VS_CTRL static void put_c(char *o, int c)      /* hundredths */
{
    put_int(o, c / 100); int i = 0; while (o[i]) ++i;
    o[i++] = '.'; o[i++] = (char)('0' + (c / 10) % 10); o[i++] = (char)('0' + c % 10); o[i] = 0;
}

VS_CTRL void vs_value_format(unsigned t, unsigned p, int v, char out[8])
{
    v = v < 0 ? 0 : v > 127 ? 127 : v;
    const int bass = t == VS_BASS_T, lead = t == VS_LEAD_T;
    if (t == VS_DRONE_T) switch (p) {
        case VS_WAVE: put_str(out, shape_text[(v * VS_SHAPES) >> 7]); return;
        case VS_RATIO: put_str(out, ratio_text[v >> 3]); return;
        case VS_INDEX: case VS_FMDEC: put_int(out, v); return;
        case VS_X1: put_c(out, disp_chrate_c(v) / 4); return;
        case VS_X2: case VS_X3: case VS_X4: put_pct(out, v); return;
        default: break;
    }
    switch (p) {
    case VS_WAVE: case VS_RATIO: case VS_X1:
        if (bass) put_str(out, vco_text[(v * VS_VCOS) >> 7]);
        else if (p == VS_WAVE) put_str(out, table_text[(v * VS_TABLES) >> 7]);
        else if (p == VS_RATIO) put_str(out, path_text[(v * VS_PATHS) >> 7]);
        else put_signed(out, v - 64);
        break;
    case VS_TUNE: vs_note_name(t, 0, out); break;
    case VS_X2: case VS_INDEX: if (lead && p == VS_INDEX) put_signed(out, v - 64); else put_signed(out, ((v * 49) >> 7) - 24); break;
    case VS_X3: case VS_FMDEC:
        if (lead && p == VS_FMDEC) { put_signed(out, v - 64); break; }
        put_signed(out, (v - 64) * 50 / 63); { int i = 0; while (out[i]) ++i; put_str(out + i, " CT"); }
        break;
    case VS_ENVAMT: case VS_BIAS: put_signed(out, v - 64); break;
    case VS_FATK: case VS_ATK: put_ms(out, v * v * 4000 / 16129); break;
    case VS_FDEC: case VS_FREL: case VS_DECAY: case VS_REL: put_ms(out, disp_decay_ms(v)); break;
    case VS_DUCKCUT: if (lead) put_str(out, ftype_text[(v * VS_FTYPES) >> 7]); else put_int(out, v); break;
    case VS_DTYPE: put_str(out, dist_text[(v * VS_NDIST) >> 7]); break;
    case VS_SUB: if (lead) { v = 10 + v * 70 / 127; put_int(out, v / 10); out[1] = '.'; put_int(out + 2, v % 10); break; }   /* wave 1.0 to 8.0 */
                 put_pct(out, v); break;
    case VS_FDBK: if (lead) { put_ms(out, disp_decay_ms(v)); break; }   /* fall through */
    case VS_X4: case VS_FSUS: case VS_SUS: case VS_GATE: case VS_DUCK: put_pct(out, v); break;
    case VS_PAN:
        if (v == 64) put_str(out, "C");
        else if (v < 64) put_suffix(out, 64 - v, "L"); else put_suffix(out, v - 64, "R");
        break;
    default: put_int(out, v); break;
    }
}

VS_CTRL void vs_mparam_format(unsigned p, char out[8])
{
    int v = st.mparam[p];
    switch (p) {
    case VS_M_CHRATE: put_c(out, disp_chrate_c(v)); break;
    case VS_M_REGEN: put_suffix(out, (int)(((int64_t)regen_q24(v) * 100 + (Q24 >> 1)) >> 24), "%"); break;
    case VS_M_TIME: put_suffix(out, (m.tk_len[0] >> 8) * 10 / 220, "MS"); break;
    case VS_M_TTONE: if (v == 64) put_str(out, "FLAT"); else if (v < 64) { put_str(out, "DARK "); put_int(out + 5, 64 - v); } else { put_str(out, "THIN "); put_int(out + 5, v - 64); } break;
    case VS_M_NODE: put_str(out, node_text[(v * VS_NNODE) >> 7]); break;
    case VS_M_SINK: put_signed(out, v - 64); break;
    case VS_M_DKFROM: put_str(out, from_text[(v * VS_NDKFROM) >> 7]); break;
    case VS_M_DKREL: put_str(out, rel_text[(v * VS_DK_RELS) >> 7]); break;
    case VS_M_DKDEPTH: case VS_M_DKTANK: put_pct(out, v); break;
    case VS_M_SWING: put_suffix(out, 50 + (v * 2475 + 6350) / 12700, "%"); break;
    default: put_int(out, v); break;
    }
}

/* ------------------------------------------------------------------ */
/* The voices, drawn                                                   */
/* ------------------------------------------------------------------ */
VS_CTRL int vs_wave_point(unsigned pos, unsigned i)
{
    const int p = (int)pos * WT_TOP / 127, back = (i & 63u) >= 32u;
    const int16_t *q = &wt[wt_now][p >> 16][(back ? 64u - (i & 63u) : i & 63u) * 4u];
    const int x = (q[0] + (((q[WT_LEN] - q[0]) * ((p & 0xffff) >> 2)) >> 14)) >> 8;
    return back ? -x : x;
}
VS_CTRL unsigned vs_scan_step(unsigned pat, unsigned s)
{
    const struct vs_pattern *p = &st.pattern[pat % VS_PATTERNS];
    const uint8_t *q = st.param[VS_LEAD_T];
    for (unsigned k = 0; k <= s && k < 32u; ++k) if (p->steps[VS_LEAD_T][s - k] & VS_STEP_ON) {   /* the note sounding here, if it is locked */
        const unsigned l = p->ext[VS_LEAD_T][s - k] & 31u;
        const int v = k <= l || l == VS_LEN_HOLD ? vs_lock_get(pat, s - k, VS_LEAD_T, VS_SUB) : -1;
        if (v >= 0) return (unsigned)v;
        break;
    }
    return (unsigned)clampi32(q[VS_SUB] + ((q[VS_INDEX] - 64) * 2 * path_at((q[VS_RATIO] * VS_PATHS) >> 7, s, p->length[VS_LEAD_T]) >> 8), 0, 127);
}
unsigned vs_scan_now(void) { return scan_view; }
VS_CTRL int vs_vco_point(unsigned w, unsigned i)
{
    static const uint8_t width[3] = { 32, 20, 10 };
    const int saw = ((int)(i & 63u) - 32) * 3, tri = 2 * iabs(saw) - 96;
    return w > 2 ? ((i & 63u) < width[w - 3u] ? 80 : -80) : w == 2 ? saw : w ? (saw + tri) / 2 : tri;
}

/* ------------------------------------------------------------------ */
/* Persistence helpers                                                 */
/* ------------------------------------------------------------------ */
/* Version 1: page 6 was GRIT, FOLD or MOTION and is page 3 now, and BASS and
 * LEAD had other voices: those start from the new sounds, all else is kept. */
VS_CTRL static unsigned v1_param(unsigned p) { return p < 8 || p > 23 ? p : p < 20 ? p + 4 : p - 12; }
VS_CTRL void vs_state_upgrade(struct vs_state *s, unsigned version)
{
    if (version > 1u) { kit_all(s); return; }               /* one sound: every pattern gets it */
    bend_defaults(s);
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        uint8_t was[VS_NPARAM];
        for (unsigned p = 0; p < VS_NPARAM; ++p) was[p] = s->param[t][p];
        for (unsigned p = 0; p < VS_NPARAM; ++p) {
            const unsigned q = v1_param(p);
            s->param[t][q] = t != VS_DRONE_T && q < 16 && q != VS_TUNE && q != VS_GLIDE ? default_kit[t][q] : was[p];
        }
        for (unsigned i = 0; i < 2; ++i) {
            uint8_t *d = s->lfo[t][i]; if (!*d || *d > VS_NPARAM) continue;
            const unsigned q = v1_param(*d - 1u);
            *d = t != VS_DRONE_T && q < 12 ? 0 : (uint8_t)(q + 1u);
        }
    }
    for (unsigned i = 0; i < VS_PATTERNS * VS_LOCKS; ++i) {
        struct vs_lock *l = &s->lock[0][0] + i;
        l->param = (uint8_t)v1_param(l->param);
        if (l->track != VS_DRONE_T && l->param < 12) l->step = 0xff;
    }
    kit_all(s);
}

VS_CTRL uint32_t vs_crc32(const void *data, size_t bytes)
{
    const uint8_t *p = (const uint8_t *)data; uint32_t c = 0xffffffffu;
    while (bytes--) {
        c ^= *p++;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* a sound: its settings and effects, LFOs and bends */
VS_CTRL static int kit_valid(const uint8_t *p, const uint8_t *l, const uint8_t *b)
{
    for (unsigned i = 0; i < offsetof(struct vs_kit, lfo); ++i) if (p[i] > 127) return 0;
    for (unsigned i = 0; i < VS_TRACKS * 2u; ++i, l += 4)
        if (l[0] > VS_NPARAM || l[1] >= VS_LFO_RATES || l[2] > 127 || l[3] >= VS_LFO_SHAPES) return 0;
    for (unsigned t = 0; t < VS_TRACKS; ++t, b += 2) if (b[0] - 1u > 23u || b[1] > 127) return 0;
    return 1;
}
VS_CTRL int vs_state_valid(const struct vs_state *s)
{
    if (!kit_valid((const uint8_t *)s, s->lfo[0][0], s->bend[0])) return 0;
    for (unsigned q = 0; q < VS_PATTERNS; ++q) if (!kit_valid((const uint8_t *)&s->kit[q], s->kit[q].lfo[0][0], s->kit[q].bend[0])) return 0;
    for (unsigned p = VS_NFX; p < VS_NMPARAM; ++p) {
        if (p == VS_M_TEMPO) { if (s->mparam[p] < 40 || s->mparam[p] > 250) return 0; }
        else if (s->mparam[p] > 127) return 0;
    }
    if (s->current >= VS_PATTERNS) return 0;
    if (s->slot >= VS_SLOTS && s->slot != 0xff) return 0;
    if (s->link > 7u) return 0;
    if (s->song_len > VS_SONG_LEN || s->song_on > 1 || s->song_stop > 1) return 0;
    for (unsigned i = 0; i < s->song_len; ++i)
        if (s->song[i].pattern >= VS_PATTERNS || !s->song[i].bars || s->song[i].bars > 64) return 0;
    for (unsigned q = 0; q < VS_PATTERNS; ++q)
        for (unsigned i = 0; i < VS_LOCKS; ++i) {
            const struct vs_lock *l = &s->lock[q][i];
            if (l->step != 0xff && (l->step >= VS_MAX_STEPS || l->track >= VS_TRACKS ||
                                    l->param >= VS_NPARAM || l->value > 127)) return 0;
        }
    for (unsigned i = 0; i < VS_NAME_LEN; ++i)
        if (s->name[i] < 0x20 || s->name[i] > 0x5f) return 0;
    for (unsigned i = 0; i < VS_PATTERNS; ++i)
        for (unsigned t = 0; t < VS_TRACKS; ++t)
            if (s->pattern[i].length[t] < 1 || s->pattern[i].length[t] > VS_MAX_STEPS) return 0;
    return 1;
}
