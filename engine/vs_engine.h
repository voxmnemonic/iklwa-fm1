/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * IKLwA: the synth sibling of CUdGEL for the M-VAVE FM-1.
 * BASS, LEAD and DRONE, a chorus, and the TANK: a feedback reverb you play.
 * Portable C (no libc math): builds for the FM-1, the host test harness
 * and the WebAssembly preview. */
#ifndef VS_ENGINE_H
#define VS_ENGINE_H
#include <stdint.h>
#include <stddef.h>

/* On the FM-1 the render path and everything it touches must live in RAM:
 * the audio interrupt keeps running while Flash is being programmed. */
#if defined(__GCC_PI32V2__)
#include "fm1.h"
#define VS_AUDIO_CODE FM1_AUDIO_CODE
#define VS_AUDIO_DATA FM1_AUDIO_DATA
#endif
#ifndef VS_AUDIO_CODE
#define VS_AUDIO_CODE
#endif
#ifndef VS_AUDIO_DATA
#define VS_AUDIO_DATA
#endif

#define VS_SR          44100
#define VS_TRACKS      3
#define VS_MAX_STEPS   64
#define VS_PATTERNS    16
enum { VS_BASS_T, VS_LEAD_T, VS_DRONE_T };

/* ---- Per-track sound parameters (all stored as 0..127), 9 pages of 4.
 * Three tracks share the slots: what the first three pages (and LEAD's last FILTER knob) mean depends on the track. ---- */
enum vs_param {
    /* BASS: OSC 1: WAVE, TUNE, NOISE, GLIDE; LEAD: TABLE: TABLE, TUNE, POSITION, GLIDE;
     * DRONE: STACK: SHAPE, TUNE, SPREAD, GLIDE */ VS_WAVE, VS_TUNE, VS_SUB, VS_GLIDE,
    /* BASS: OSC 2: WAVE, PITCH, FINE, LEVEL; LEAD: SCAN: PATH, TRAVEL, ENV>POS, ENV TIME;
     * DRONE: FM: RATIO, INDEX, DRIFT, FDBK */ VS_RATIO, VS_INDEX, VS_FMDEC, VS_FDBK,
    /* BASS: OSC 3: WAVE, PITCH, FINE, LEVEL; LEAD: OSC 2: OFFSET, PITCH, FINE, LEVEL;
     * DRONE: MOTION: RATE, DEPTH, BREATH, SWAY */ VS_X1, VS_X2, VS_X3, VS_X4,
    /* FILTER (LEAD: TYPE for the last) */ VS_CUT, VS_RES, VS_ENVAMT, VS_DUCKCUT,
    /* F.ENV  */ VS_FATK, VS_FDEC, VS_FSUS, VS_FREL,
    /* AMP    */ VS_ATK, VS_DECAY, VS_SUS, VS_REL,
    /* DIRT   */ VS_DRIVE, VS_DTYPE, VS_SHAPE, VS_BIAS,
    /* SEND   */ VS_CHO, VS_VRB, VS_DUCK, VS_ACCENT,
    /* OUT    */ VS_LEVEL, VS_PAN, VS_GATE, VS_VEL,
    VS_NPARAM
};

/* ---- Master / FX parameters (0..127), 6 pages of 4 ---- */
enum vs_mparam {
    /* CHORUS */ VS_M_CHRATE, VS_M_CHDEPTH, VS_M_CHWIDTH, VS_M_CHRET,
    /* TANK   */ VS_M_DENSE, VS_M_REGEN, VS_M_TIME, VS_M_TTONE,
    /* NODE   */ VS_M_TDRIVE, VS_M_NODE, VS_M_WANDER, VS_M_SINK,
    /* DUCK   */ VS_M_DKFROM, VS_M_DKDEPTH, VS_M_DKREL, VS_M_DKTANK,
    /* OUTPUT */ VS_M_TRET, VS_M_DRIVE, VS_M_TONE, VS_M_OUT,
    /* GLOBAL */ VS_M_TEMPO, VS_M_SWING, VS_M_LENGTH, VS_M_PATTERN,   /* the last two: key, scale */
    VS_NMPARAM
};
#define VS_NFX VS_M_TEMPO            /* the ones before GLOBAL are part of each pattern's sound */
enum { VS_NODE_CLEAN, VS_NODE_GRIT, VS_NODE_FOLD, VS_NODE_RUST, VS_NNODE };
/* What ducks: AUTO = CUdGEL's KICK while it is heard, else every beat; BEAT;
 * then one of CUdGEL's eight tracks (MIDI notes 36-43); ANY of them. */
enum { VS_DK_AUTO, VS_DK_BEAT, VS_DK_TRACK, VS_DK_ANY = VS_DK_TRACK + 8, VS_NDKFROM };
#define VS_DK_RELS 8
#define VS_SHAPES 8                 /* the DRONE's stacks */

#define VS_VCOS 6                   /* BASS's waves */
#define VS_TABLES 10                /* LEAD's wavetables, VS_WAVES waves in each */
#define VS_WAVES 8
#define VS_PATHS 5                  /* how its steps travel through one */
#define VS_FTYPES 5                 /* and its filter's types */

enum vs_dist { VS_D_SOFT, VS_D_HARD, VS_D_FOLD, VS_D_RECT, VS_D_FUZZ, VS_D_RASP, VS_NDIST };

/* Step flags */
#define VS_STEP_ON      0x01u
#define VS_STEP_ACCENT  0x02u
#define VS_STEP_RATCHET 0x0cu   /* (flags>>2)&3 -> 1..4 hits */
#define VS_STEP_NOTE    0xf0u   /* flags>>4: scale degree 0..15 above TUNE (minor) */

/* A parameter lock: one sound parameter of one track, set for one step.
 * step 0xff = unused. Each pattern has a pool of VS_LOCKS. */
#define VS_LOCKS 16
struct vs_lock { uint8_t step, track, param, value; };

/* Song: a list of patterns, each played for a number of 16-step bars. */
#define VS_SONG_LEN 64
struct vs_song_step { uint8_t pattern, bars; };   /* pattern 0..15, bars 1..64 */

#define VS_LEN_HOLD 31u
struct vs_pattern {
    uint8_t steps[VS_TRACKS][VS_MAX_STEPS];
    uint8_t ext[VS_TRACKS][VS_MAX_STEPS];    /* bits 0-4: length in steps - 1 (31: held until the next note);
                                              * bits 5-7: DRONE stack for this note, 0 = the track's;
                                              * BASS and LEAD: the bend on this step, played or not (VS_BEND_*) */
    uint8_t length[VS_TRACKS];     /* 1..64 */
};

/* Everything that makes a pattern's sound: the three tracks, their LFOs and
 * bends, and the effects. Laid out as the start of struct vs_state is. */
struct vs_kit {
    uint8_t param[VS_TRACKS][VS_NPARAM], fx[VS_NFX];
    uint8_t lfo[VS_TRACKS][2][4], bend[VS_TRACKS][2];
};

/* Persistent state: everything a save writes. param, mparam, lfo and bend are
 * the sound in use, the current pattern's; its own kit is only brought up to
 * date when another pattern takes over. */
struct vs_state {
    uint8_t param[VS_TRACKS][VS_NPARAM];
    uint8_t mparam[VS_NMPARAM];
    uint8_t mute;                  /* bit per track */
    uint8_t current;               /* pattern index */
    struct vs_pattern pattern[VS_PATTERNS];
    char name[12];                 /* project name, A-Z 0-9 space - # (no terminator) */
    uint8_t slot;                  /* project slot it was last saved to/loaded from, 0xff none */
    uint8_t link;                  /* VS_LINK_* : what it takes from CUdGEL */
    struct vs_lock lock[VS_PATTERNS][VS_LOCKS];
    struct vs_song_step song[VS_SONG_LEN];
    uint8_t song_len, song_on, song_stop;
    uint8_t lfo[VS_TRACKS][2][4];  /* two LFOs a track: DEST (0 off, 1.. sound entry), RATE, DEPTH (64 = 0), SHAPE */
    uint8_t punch[VS_PATTERNS][6]; /* punch-in lane: BLOOM, ENTOMB, DROWN; [row*2 + s/8] bit s%8 = step s of each bar */
    uint8_t bend[VS_TRACKS][2];    /* since version 2: RANGE 1..24 semitones, SLIDE */
    struct vs_kit kit[VS_PATTERNS]; /* since version 3: every pattern's sound */
};
enum { VS_LINK_CLOCK = 1, VS_LINK_PATTERN = 2, VS_LINK_MOVES = 4 };
#define VS_SLOTS 16
#define VS_NAME_LEN 12

/* One track's sound on its own, as the FILES page stores it: everything ENV
 * and LFO set, and how far and fast the track bends. A save has its own
 * version (VS_SND_VERSION in firmware/screen.c). */
struct vs_sound {
    char name[VS_NAME_LEN];
    uint8_t param[VS_NPARAM], lfo[2][4], bend[2];
};
#define VS_BUILTIN 6                /* sounds each track ships with, in its first slots */

/* Performance moves, held from the panel, the lane or CUdGEL: the same keys as
 * its SWARM, RELAPSE, RUPTURE and POSSESSED. They all play the TANK. */
enum { VS_PERF_BLOOM = 1, VS_PERF_ENTOMB = 2, VS_PERF_DROWN = 4, VS_PERF_DESCENT = 8 };

/* --- Lifecycle --- */
void vs_engine_init(void);                         /* and the first stock project */
struct vs_state *vs_state(void);
#define VS_STOCKS 3                 /* the projects it ships with, in the last slots */
void vs_engine_load_stock(unsigned i);             /* then vs_engine_apply_all */
const char *vs_stock_name(unsigned i);             /* VS_NAME_LEN characters, or 0 */
void vs_engine_apply_all(void);                    /* after loading a state */

/* --- Control-context edits (UI / MIDI task) --- */
void vs_param_set(unsigned track, unsigned p, int value);
/* Parameter locks (control context). get: the value or -1. set: 0, or -1 when the
 * pattern's pool is full. clear: step 0xff = every step; returns how many went. */
int vs_lock_get(unsigned pattern, unsigned step, unsigned track, unsigned param);
int vs_lock_set(unsigned pattern, unsigned step, unsigned track, unsigned param, int value);
unsigned vs_lock_clear(unsigned pattern, unsigned step, unsigned track);
unsigned vs_lock_count(unsigned pattern);
/* Call often from the control loop: readies the sound for the next locked steps. */
void vs_locks_prepare(void);
/* Song mode: PLAY starts at entry `from`; status gives the entry and bar playing
 * (entry 0xff when the song is not running). */
void vs_song_from(unsigned entry);
void vs_song_status(unsigned *entry, unsigned *bar);
void vs_value_format(unsigned track, unsigned p, int value, char out[8]);
void vs_mparam_set(unsigned p, int value);
void vs_trigger(unsigned track, unsigned velocity);   /* panel task, queued, 1..127 */
void vs_midi_note(unsigned track, unsigned note, unsigned velocity); /* MIDI task: any note, 0 = off */
void vs_duck_hit(unsigned track, unsigned velocity);   /* MIDI task: CUdGEL's track 0-7 was hit */
void vs_link_perf(unsigned mask);                 /* MIDI task: CUdGEL's held moves (VS_PERF_*) */
int vs_linked(void);                              /* clock or hits heard in the last seconds */
void vs_link_alive(void);                         /* MIDI task: something came from CUdGEL */
void vs_link_cue(unsigned v);                     /* MIDI task: whose line it is, 0..127 (vs_ui.c, her_talk) */
unsigned vs_link_cue_now(void);                   /* the last one in the low byte, a count above it; 0: none yet */
unsigned vs_duck_view(void);                      /* 0..255: how far down the kick has it now */
unsigned vs_duck_lane(void);                      /* bit s: a duck fell on step s of the bar */
unsigned vs_tank_view(void);                      /* 0..255: how full the TANK is */
unsigned vs_perf_now(void);                       /* every move in force: held, lane, link */
void vs_trigger_note(unsigned track, unsigned velocity, unsigned note);  /* panel task, note 0..15 */
void vs_hold(unsigned track_mask);   /* keys down; a synth note played from one sustains until it lifts */
void vs_note_name(unsigned track, unsigned note, char out[5]);   /* e.g. "F#3" for a step note */
void vs_transport(int run);                        /* 1 start, 0 stop */
void vs_clock_pulse(void);                         /* MIDI task: a MIDI clock, 24 a beat */
unsigned vs_clock_tempo(void);                     /* the incoming clock's BPM * 16; 0: none, or not sure yet */
int  vs_clock_wobble(void);                        /* how far off its pulses come, ms; -1: no clock */
int  vs_running(void);
void vs_perf(unsigned mask);
unsigned vs_lane_now(void);   /* the punch-in lane: bits 0-2 firing (as VS_PERF_*), 4-7 its step; 0 when stopped */
void vs_pattern_select(unsigned index);            /* queued to bar end if running */
unsigned vs_pattern_pending(void);                 /* 0xff when none */
void vs_pattern_copy(unsigned to);                 /* the current one, its locks, moves and sound */
unsigned vs_pattern_live(void);                    /* whose sound the state holds: the current one, a moment later */
void vs_record_hit(unsigned track, unsigned accent); /* quantized live record */
void vs_record_note(unsigned track, unsigned accent, unsigned note);   /* with its note */

/* Pitch bends. By hand: dir -1, 0, 1 takes a track RANGE down or up for as long
 * as it is held. In the pattern: every step of BASS and LEAD has a level, -3..3:
 * a semitone, a whole tone, or RANGE. SLIDE is how long the pitch takes. */
void vs_bend(unsigned track, int dir);
void vs_midi_bend(unsigned track, int v);          /* MIDI task: -8192..8191 */
int vs_bend_level(unsigned ext);                   /* a step's ext byte: its level */
uint8_t vs_bend_ext(unsigned ext, int level);      /* and the byte with another */
int vs_bend_semis(unsigned track, int level);
int vs_bend_now(unsigned track);                   /* semitones, Q8 */

/* --- Read-back for the UI --- */
unsigned vs_track_position(unsigned track);        /* current step index */
unsigned vs_track_activity(unsigned track);        /* 0..255 envelope for meters */
unsigned vs_cut_now(unsigned track);               /* 0..127: where its filter is, envelope, LFOs, locks and duck included */
unsigned vs_track_hits(unsigned track);            /* counts triggers (wraps at 256): a change = a new hit */
unsigned vs_output_peak(void);                     /* 0..255 */

/* --- Audio context --- */
VS_AUDIO_CODE void vs_render(int32_t *out_q23, unsigned frames); /* interleaved L/R */

/* --- Text helpers for the UI --- */
const char *vs_param_name(unsigned p);
/* A track's sound: read it (its name is left alone), use it, or a built-in one */
void vs_sound_get(unsigned track, struct vs_sound *s);
void vs_sound_set(unsigned track, const struct vs_sound *s);
int vs_sound_builtin(unsigned track, unsigned i, struct vs_sound *s);   /* 0: there is none at i */
/* The nine sound pages: page p holds parameters p * 4 .. p * 4 + 3. */
const char *vs_sound_page(unsigned track, unsigned page);
const char *vs_param_label(unsigned track, unsigned p);
const char *vs_shape_name(unsigned shape);
const int8_t *vs_shape_semis(unsigned shape);         /* four of them */
void vs_engine_new_project(void);   /* the same sounds, every pattern empty, no song */
/* LFOs: the panel task calls vs_lfo_tick often; it moves each track's sound
 * around its settings without touching them, and swaps the sound when the
 * pattern changes. */
void vs_lfo_tick(uint32_t now_ms);
int vs_lfo_value(unsigned t, unsigned i);          /* -256..256, the LFO's output now */
const char *vs_lfo_rate_name(unsigned r);          /* r < VS_LFO_RATES */
const char *vs_lfo_shape_name(unsigned s);         /* s < VS_LFO_SHAPES */
#define VS_LFO_RATES 8
#define VS_LFO_SHAPES 5
unsigned vs_scale_step(int d);
unsigned vs_key_step(int d);                     /* the key: 0-11 = C-B, 12 = each track's TUNE */
void vs_octave(unsigned track, int d);           /* TUNE an octave up (d > 0) or down */                   /* the step notes' scale: move it, and/or read it */
const char *vs_scale_name(unsigned scale);
const char *vs_mparam_name(unsigned p);
void vs_param_format(unsigned track, unsigned p, char out[8]);
void vs_mparam_format(unsigned p, char out[8]);
const char *vs_track_name(unsigned track);
/* Transfer curve of a dirt stage for display (-1 = master). The audio side
 * computes it, so the panel task needs no floating point. read returns the
 * type; out[] holds 64 points, -120..120 (100 = full scale). */
void vs_curve_request(int track);
unsigned vs_curve_read(int8_t out[64]);
/* Raised around Flash erase/write: the audio side then skips non-RAM setup. */
void vs_flash_busy(int busy);

/* --- LEAD's wavetable, for the screen --- */
int vs_wave_point(unsigned pos, unsigned i);       /* the wave at table position pos (0..127), i 0..63 of a turn: -128..127 */
unsigned vs_scan_step(unsigned pattern, unsigned step);   /* where in the table that step plays, 0..127 */
unsigned vs_scan_now(void);                        /* where it is right now */
int vs_vco_point(unsigned wave, unsigned i);       /* a BASS wave, i 0..63 of a turn: -100..100 */

/* --- Persistence helpers --- */
void vs_state_upgrade(struct vs_state *s, unsigned version);   /* 1: BASS and LEAD had other voices; 1, 2: one sound for every pattern */
uint32_t vs_crc32(const void *data, size_t bytes);
int vs_state_valid(const struct vs_state *s);

#endif
