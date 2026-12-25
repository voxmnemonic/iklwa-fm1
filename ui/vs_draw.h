/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * The synth's screens: CUdGEL's pages in negative, included by vs_ui.c.
 * Only drawing lives here: the panel logic, pages and controls are in vs_ui.c.
 *
 * Red on black. Its own flourishes: notes sit in the grid at their pitch, the
 * lane under it shows what CUdGEL's KICK takes away, the TANK is a vessel
 * that fills with the tail, and her eyes open on every kick. */
#define BG    C_BG      /* black */
#define INK   C_INK     /* red */

/* --- basics --- */
static void dotted(int x, int y, int w)
{
    for (int i = 0; i < w; i += 3) vs_gfx_pixel(x + i, y, INK);
}
static void frame2(int x, int y, int w, int h, uint8_t c)
{
    vs_gfx_frame(x, y, w, h, c); vs_gfx_frame(x + 1, y + 1, w - 2, h - 2, c);
}
static int bold_right(int xr, int y, const char *s, uint8_t c, int scale)
{
    return vs_gfx_text_bold(xr - vs_gfx_text_bold_width(s, scale), y, s, c, scale);
}
/* A framed tag, or a solid one when on. Returns its width. */
static int chip(int x, int y, const char *s, int on, int scale)
{
    int w = vs_gfx_text_bold_width(s, scale) + 6, h = 8 * scale + 4;
    if (on) vs_gfx_rect(x, y, w, h, INK);
    else vs_gfx_frame(x, y, w, h, INK);
    vs_gfx_text_bold(x + 3, y + 2, s, on ? BG : INK, scale);
    return w;
}
/* One flat bar: an outline, filled to the value. */
static void bar(int x, int y, int w, int h, int v, int max, uint8_t c)
{
    frame2(x, y, w, h, c);
    int f = max > 0 ? v * w / max : 0;
    if (f > w) f = w;
    if (f > 0) vs_gfx_rect(x, y, f, h, c);
}

/* Battery ADC readings for an empty and a full cell (a guess until it is
 * measured: about 3.5 V and 4.15 V through a 1:2 divider on a 3.3 V ADC).
 * The GLOBAL page shows the live reading. */
#define VS_BAT_EMPTY 540
#define VS_BAT_FULL  645
/* A black banner, rotting a little: static specks and a row or two shoved
 * sideways now and then, as on CORRUPT (which shoves harder). */
static void glitch_rows(int y0, int y1, int n, int amp);
static void banner_rot(int y0, int y1, int x1)
{
    for (int i = 0; i < 24; ++i) vs_gfx_pixel((int)(vs_gfx_rand() % (unsigned)x1), y0 + (int)(vs_gfx_rand() % (unsigned)(y1 - y0)), BG);
    if ((vs_gfx_rand() & 3u) == 0) glitch_rows(y0, y1, 1, 3);
}
static int ducked(void) { return vs_duck_view() > 70u; }
/* Header: small heavy type on the left, the eye and the tempo on the right. */
static void top(const char *left, uint32_t now)
{
    unsigned pf = vs_perf_now();
    if (ui.view == VIEW_PUNCH) pf &= VS_PERF_DESCENT;   /* the lane page lights its own three */
    if (pf) {                                    /* a move is on: its name takes the page's place up here */
        static const char *const mv[4] = { "BLOOM", "ENTOMB", "DROWN", "DESCENT" };
        char m[32] = "";
        for (int i = 0; i < 4; ++i) if (pf >> i & 1u) { if (m[0]) scat(m, "+", sizeof m); scat(m, mv[i], sizeof m); }
        vs_gfx_rect(0, 0, 166, 15, INK);
        if (vs_gfx_text_bold_width(m, 1) < 160) vs_gfx_text_bold(4, 4, m, BG, 1); else vs_gfx_text(4, 4, m, BG, 1);
    } else vs_gfx_text_bold(4, 4, left, INK, 1);
    char b[8]; sint(b, vs_state()->mparam[VS_M_TEMPO], 1);
    int w = vs_gfx_text_bold_width(b, 1);
    vs_gfx_text_bold(VS_W - 4 - w, 4, b, INK, 1);
    int ex = VS_W - 4 - w - 10, ey = 7;          /* the eye: open and blinking while running */
    if (ui.bat16) {                              /* the battery: four bars, the last one blinks when low */
        int lv = (ui.bat16 / 16 - VS_BAT_EMPTY) * 4 / (VS_BAT_FULL - VS_BAT_EMPTY) + 1;
        lv = lv < 0 ? 0 : (lv > 4 ? 4 : lv);
        int bx = ex - 5 - 23;
        vs_gfx_frame(bx, 3, 17, 9, INK); vs_gfx_rect(bx + 17, 5, 2, 5, INK);
        if (lv > 1 || (now / 400) & 1)
            for (int i = 0; i < (lv ? lv : 1); ++i) vs_gfx_rect(bx + 2 + i * 4, 5, 3, 5, INK);
    }
    {   /* the link: two rings, joined once CUdGEL is heard; they fill on a hit */
        int on = vs_linked(), lx = ex - 5 - 42;
        vs_gfx_frame(lx, 4, 8, 7, INK); vs_gfx_frame(lx + (on ? 6 : 10), 4, 8, 7, INK);
        if (on && ducked()) { vs_gfx_rect(lx + 2, 6, 4, 3, INK); vs_gfx_rect(lx + 8, 6, 4, 3, INK); }
    }
    vs_gfx_hline(ex - 5, ey, 11, INK);
    if (vs_running() && (now / 120) % 16 != 0) {
        vs_gfx_rect(ex - 2, ey - 2, 5, 5, INK); vs_gfx_rect(ex - 1, ey - 1, 3, 3, BG); vs_gfx_pixel(ex, ey, INK);
    }
    vs_gfx_hline(0, 15, VS_W, INK);
}

/* --- In plain words, what a knob does: the footer says it for the one turned
 * last. One string after another (a table of pointers would cost flash), 33
 * letters at most. */
static const char knob_words[] =
    /* 0: the sound entries, as BASS has them */
    "WAVE OF THE FIRST OSCILLATOR\0"
    "ROOT PITCH OF THE TRACK\0"
    "ADDS HISS\0"
    "SLIDES BETWEEN TOUCHING NOTES\0"
    "WAVE OF THIS OSCILLATOR\0"
    "ITS PITCH, IN SEMITONES\0"
    "A LITTLE OUT OF TUNE: THICKER\0"
    "HOW LOUD IT IS\0"
    "LOWER IS DARKER, HIGHER BRIGHTER\0"
    "WHISTLE AT THE CUTOFF\0"
    "HOW FAR F.ENV MOVES THE CUTOFF\0"
    "HOW MUCH THE DUCK DARKENS IT\0"
    "TIME FOR THE FILTER TO OPEN\0"
    "TIME TO FALL TO F.SUSTAIN\0"
    "FILTER LEVEL WHILE NOTE IS HELD\0"
    "FILTER FADE AFTER THE NOTE\0"
    "TIME TO FADE IN\0"
    "TIME TO FALL TO SUSTAIN\0"
    "LEVEL WHILE THE NOTE IS HELD\0"
    "FADE OUT AFTER THE NOTE ENDS\0"
    "HOW HARD IT HITS THE DISTORTION\0"
    "KIND OF DISTORTION\0"
    "CHARACTER OF THAT DISTORTION\0"
    "MAKES THE DISTORTION LOPSIDED\0"
    "HOW MUCH GOES TO THE CHORUS\0"
    "HOW MUCH GOES TO THE TANK REVERB\0"
    "HOW FAR THE KICK PUSHES IT DOWN\0"
    "HOW MUCH ACCENTS STAND OUT\0"
    "TRACK VOLUME\0"
    "LEFT TO RIGHT\0"
    "NOTE LENGTH WITHIN ITS STEP\0"
    "REMOVES LOW END\0"
    /* 32: LEAD: TABLE, SCAN, OSC 2's OFFSET, the filter's TYPE */
    "WHICH SET OF 8 WAVES\0"
    "WHERE IN THE TABLE IT PLAYS\0"
    "HOW THE STEPS TRAVEL\0"
    "HOW FAR THEY GO, UP OR DOWN\0"
    "EACH NOTE STARTS OFF BY THIS MUCH\0"
    "HOW LONG IT TAKES TO COME BACK\0"
    "READS FURTHER ON THAN OSC 1\0"
    "WHICH PART OF THE SOUND IT KEEPS\0"
    /* 40: DRONE: STACK, FM, MOTION */
    "THE CHORD IT STACKS ON A NOTE\0"
    "WIDER, AND SLIGHTLY OUT OF TUNE\0"
    "FM PITCH: SETS THE OVERTONES\0"
    "HOW MUCH FM: MORE IS BRIGHTER\0"
    "SLOW PITCH WANDER\0"
    "FM FEEDBACK: EDGE, THEN NOISE\0"
    "SPEED OF THE BREATHING\0"
    "HOW DEEP IT BREATHES\0"
    "ADDS A BREATH OF NOISE\0"
    "ROCKS IT SIDE TO SIDE\0"
    /* 50: the effects, then GLOBAL, in vs_mparam order */
    "HOW FAST IT SWIRLS\0"
    "HOW STRONGLY IT WOBBLES\0"
    "MONO TO WIDE STEREO\0"
    "CHORUS VOLUME\0"
    "SEPARATE ECHOES TO SMOOTH REVERB\0"
    "TAIL LENGTH. PAST 100% IT GROWS\0"
    "SMALL SPACE TO LARGE\0"
    "DARKER OR THINNER WITH EACH PASS\0"
    "OVERDRIVE INSIDE THE TAIL\0"
    "KIND OF OVERDRIVE. CLEAN: NONE\0"
    "TAIL DRIFTS IN PITCH\0"
    "TAIL SINKS BELOW 0, CLIMBS ABOVE\0"
    "WHAT PUSHES THE SOUND DOWN\0"
    "HOW FAR IT DROPS\0"
    "HOW LONG IT TAKES TO COME BACK\0"
    "HOW MUCH THE TANK DUCKS TOO\0"
    "TANK REVERB VOLUME\0"
    "DISTORTION ON THE WHOLE MIX\0"
    "LOWER IS DARKER\0"
    "FINAL VOLUME\0"
    "SPEED IN BEATS PER MINUTE\0"
    "DELAYS EVERY SECOND STEP\0"
    "STEPS IN THE SELECTED TRACK\0"
    "PATTERN THAT PLAYS\0"
    /* 74: LFO */
    "WHICH SETTING IT MOVES\0"
    "HOW LONG ONE CYCLE TAKES\0"
    "HOW FAR, AND WHICH WAY\0"
    "HOW IT MOVES\0"
    /* 78: KEYS */
    "ROOT NOTE FOR ALL TRACKS\0"
    "WHICH NOTES THE KEYS PLAY\0"
    "MOVES THIS TRACK BY OCTAVES\0"
    "WHICH TRACK THE KEYS PLAY\0"
    /* 82: BEND */
    "THE BEND THE WHITE KEYS PAINT\0"
    "HOW FAR A HELD OCT KEY BENDS\0"
    "HOW LONG THE PITCH TAKES\0";
enum { HELP_M = 50, HELP_LFO = 74, HELP_KEY = 78, HELP_BEND = 82 };
static const char *help_at(int i) { const char *p = knob_words; while (i--) while (*p++) { } return p; }
static const char *help_sound(int t, int p)
{
    /* the first three pages: BASS's OSC 3 as its OSC 2, then LEAD's, DRONE's */
    static const uint8_t own[3][12] = { { 0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7 }, { 32, 1, 33, 3, 34, 35, 36, 37, 38, 5, 6, 7 },
                                        { 40, 1, 41, 3, 42, 43, 44, 45, 46, 47, 48, 49 } };
    return help_at(p < 12 ? own[t][p] : t == VS_LEAD_T && p == VS_DUCKCUT ? 39 : p - 4);
}
/* the footer of a page of four knobs, or 0: no knob turned here yet */
static const char *knob_help(void)
{
    int k = ui.knob_focus;
    if (k > 3) return 0;
    switch (ui.view) {
    case VIEW_SOUND: return help_sound(ui.track, SOUND_P(k));
    case VIEW_FX: return help_at(HELP_M + ui.fx_page * 4 + k);
    case VIEW_GLO: return help_at(HELP_M + VS_M_TEMPO + k);
    case VIEW_LFO: return help_at(HELP_LFO + k);
    case VIEW_KEY: return help_at(HELP_KEY + k);
    case VIEW_BEND: return k < 3 ? help_at(HELP_BEND + k) : 0;
    default: return 0;
    }
}

static void bottom(uint32_t now, const char *hint)
{
    vs_gfx_rect(0, 224, VS_W, 16, BG);
    int x0 = 0;
    if (ui.live) { vs_gfx_rect(0, 225, 34, 15, INK); vs_gfx_text_bold(4, 229, "LIVE", BG, 1); x0 = 36; }
    if (ui.keys) { vs_gfx_rect(x0, 225, 34, 15, INK); vs_gfx_text_bold(x0 + 3, 229, "KEYS", BG, 1); x0 += 36; }
    if ((int32_t)(ui.notice_until - now) > 0 && ui.notice[0]) {     /* notices: a solid bar */
        vs_gfx_rect(x0, 225, VS_W - x0, 15, INK);
        vs_gfx_text_center((x0 + VS_W) / 2, 229, ui.notice, BG, 1);
    } else {
        vs_gfx_hline(0, 224, VS_W, INK);
        int w = vs_gfx_text_width(hint, 1), room = VS_W - x0;
        vs_gfx_text(w > room ? x0 + 2 : x0 + (room - w) / 2, 229, hint, INK, 1);
    }
}

/* --- She Who Weeps's words, typed out a letter at a time ---
 * wrap > 0: her line breaks become spaces and the text wraps at that many
 * characters, left-aligned at x (a flourish under a page); wrap == 0: her
 * own line breaks, centered. */
static void her_words(int x, int y, int lh, int max_lines, int wrap, uint8_t c, uint32_t now)
{
    int speaking;
    const char *say = she_says(now, &speaking);
    static const char *shown; static uint32_t shown_at;
    if (say != shown) { shown = say; shown_at = now; }
    int reveal = (int)((now - shown_at) / 40u);
    char ln[3][40]; int len[3] = { 0, 0, 0 }, nl = 0, brk = 0;
    if (max_lines > 3) max_lines = 3;
    for (const char *p = say; *p && nl < max_lines;) {          /* lay the whole line out first */
        if (*p == ' ' || *p == '\n') { brk |= *p == '\n'; ++p; continue; }
        int wl = 0;
        while (p[wl] && p[wl] != ' ' && p[wl] != '\n') ++wl;
        if (len[nl] && (wrap ? len[nl] + 1 + wl > wrap : brk)) { if (++nl >= max_lines) break; }
        else if (len[nl]) ln[nl][len[nl]++] = ' ';
        for (int k = 0; k < wl && len[nl] < 39; ++k) ln[nl][len[nl]++] = p[k];
        p += wl; brk = 0;
    }
    int lines = nl < max_lines ? nl + 1 : max_lines, left = reveal, cursor = 0;
    for (int i = 0; i < lines; ++i) {                            /* then show what is typed so far */
        int n = len[i] < left ? len[i] : (left > 0 ? left : 0);
        int lx = wrap ? x : VS_W / 2 - (len[i] * 6 - 1) / 2;
        ln[i][n] = 0;
        int ex = vs_gfx_text(lx, y + i * lh, ln[i], c, 1);
        if (!cursor && n < len[i]) {
            cursor = 1;
            if ((now / 120u) & 1u) vs_gfx_rect(ex, y + i * lh + 7, 5, 1, c);
        }
        left -= len[i];
    }
}

/* --- hits: a flash on every trigger, read from the engine's hit counter,
 * so quiet tracks flash too and long kicks don't stay lit --- */
static uint8_t hit_seen[VS_TRACKS]; static uint32_t hit_at[VS_TRACKS];
static void hits_update(uint32_t now)
{
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        uint8_t h = (uint8_t)vs_track_hits(t);
        if (h != hit_seen[t]) { hit_seen[t] = h; hit_at[t] = now; }
    }
}
static int hit_flash(int t, uint32_t now) { return hit_at[t] && now - hit_at[t] < 90u; }

struct row { const char *name; char value[12]; int v, max, locked; };

/* --- the live icon beside a sound page's band: what its four knobs do,
 * redrawn from the values shown (locks included). --- */
enum { IK_FM, IK_SEND, IK_OUT, IK_ADSR, IK_OPS, IK_FILTER = IK_OPS, IK_DIRT, IK_STACK, IK_MOTION, IK_VCO, IK_WAVE };
static const uint8_t page_icon[VS_TRACKS][3] = { { IK_VCO, IK_VCO, IK_VCO }, { IK_WAVE, IK_WAVE, IK_WAVE }, { IK_STACK, IK_FM, IK_MOTION } };
static const uint8_t rest_icon[6] = { IK_FILTER, IK_ADSR, IK_ADSR, IK_DIRT, IK_SEND, IK_OUT };
static int icon_wave(int w, int p)              /* one turn = 256, out +-100 */
{
    p &= 255;
    if (w == 3) return 100;                      /* level: an envelope alone */
    int x = p & 127, y = x * (128 - x) / 41;    /* sine, near enough */
    return p & 128 ? -y : y;
}
/* The picture voice's settings, and what each page's knobs set them to: a
 * table rather than code, which keeps the whole thing in a few hundred bytes. */
enum { P_AMP, P_F, P_W1, P_DEC, P_ATK, P_SUS, P_RELAT, P_REL, P_IDX, P_RAT, P_FDEC, P_FB, P_NZ, P_CLICK, P_UNI, NP };
static const int16_t icon_def[NP] = { 100, 192, 0, 250, 0, 0, 64, 256, 0, 16, 256, 0, 0, 0, 0 };
/* one setting: knob (K1-K4, or 4: none) times mul, shifted, plus add (bit 4 of sh: add is doubled) */
struct icon_op { uint8_t dk, mul, sh, add; };
#define IO(dst, k, mul, sh, add) { (uint8_t)((dst) | (k) << 5), (uint8_t)(int8_t)(mul), (uint8_t)((sh) | ((add) > 255 ? 16 : 0)), (uint8_t)((add) > 255 ? (add) / 2 : (add)) }
#define IC(dst, v) IO(dst, 4, 0, 0, v)
#define IDK(dst, k) IO(dst, k, 40, 7, 216)     /* a decay knob, as a per-point multiplier (Q8) */
static const struct icon_op icon_ops[] = {
    /* FM     */ IC(P_F, 128), IO(P_RAT, 0, 45, 5, 4), IO(P_IDX, 1, 2, 0, 0), IDK(P_FDEC, 2), IO(P_FB, 3, 1, 0, 0), IC(P_DEC, 252),
    /* SEND   */ IC(P_F, 256), IO(P_DEC, 1, 1, 2, 220), IC(P_CLICK, 100), IO(P_NZ, 1, 1, 0, 0), IO(P_IDX, 0, 1, 1, 0), IC(P_RAT, 2),
    /* OUT    */ IO(P_AMP, 0, 100, 7, 0), IO(P_RELAT, 2, 1, 2, 4), IC(P_REL, 120),
    /* ADSR   */ IC(P_UNI, 1), IC(P_W1, 3), IO(P_ATK, 0, 21, 7, 1), IDK(P_DEC, 1), IO(P_SUS, 2, 2, 0, 0), IC(P_RELAT, 44), IDK(P_REL, 3),
};
/* where each page's entries start, in IK_ order, and the end */
static const uint8_t icon_op0[] = { 0, 6, 12, 15, 22 };
_Static_assert(sizeof icon_ops / sizeof icon_ops[0] == 22 && sizeof icon_op0 == IK_OPS + 1, "icon_op0 out of step with icon_ops");

/* a track's filter response, its cutoff at point cp of 64 */
static void filter_pts(int t, int cp, int res, int k4, int8_t *o)
{
    const int type = t == VS_LEAD_T ? (k4 * VS_FTYPES) >> 7 : 0;
    for (int i = 0; i < 64; ++i) {
        int dd = i - cp, a = dd < 0 ? -dd : dd, hump = res * 60 / 127 * 4 / (4 + a), y = 40 + hump;
        if (type == 0) y -= dd > 0 ? dd * (t ? 5 : 9) : 0;              /* LOW: BASS's is the steeper */
        else if (type == 1) y -= a * 5;                                 /* BAND */
        else if (type == 2) y += dd < 0 ? dd * 5 : 0;                   /* HIGH */
        else if (type == 3) y = 40 - 480 / (4 + a);                     /* NOTCH */
        else y += hump;                                                 /* PEAK */
        o[i] = (int8_t)(y < -100 ? -100 : y > 100 ? 100 : y);
    }
}
static void icon_pts(int k, const struct row *r, uint32_t now, int8_t *o)
{
    if (k == IK_FILTER) {                       /* swept live by ENV AMT */
        filter_pts(ui.track, r[0].v / 2 + (r[2].v - 64) * (63 - (int)(now / 16u % 64u)) / 128, r[1].v, r[3].v, o);
        return;
    }
    int P[NP];
    for (int i = 0; i < NP; ++i) P[i] = icon_def[i];
    for (int j = icon_op0[k]; j < icon_op0[k + 1]; ++j) {
        const struct icon_op *op = &icon_ops[j];
        int src = op->dk >> 5;
        P[op->dk & 31] = (src < 4 ? r[src].v * (int8_t)op->mul >> (op->sh & 7) : 0) + (op->add << (op->sh >> 4));
    }
    if (P[P_RELAT] < 5) P[P_RELAT] = 64;        /* OUT's GATE at 0: no gate */
    int atk = P[P_ATK], sus = P[P_SUS], e = atk ? 0 : 256, ie = 256, p1 = (int)(now / 4u), pm = 0, prev = 0;
    uint32_t rng = 0x2545f491u + (now / 120u) * 2654435761u;
    for (int i = 0; i < 64; ++i) {
        if (i < atk) e = (i + 1) * 256 / atk;
        else if (i >= P[P_RELAT]) e = e * P[P_REL] >> 8;
        else e = sus + ((e - sus) * P[P_DEC] >> 8);
        int m = P[P_IDX] * ie >> 8; ie = ie * P[P_FDEC] >> 8;
        pm += P[P_F] * P[P_RAT] >> 4; p1 += P[P_F];
        int x = prev = icon_wave(P[P_W1], (p1 >> 4) + m * icon_wave(0, (pm >> 4) + (P[P_FB] * prev >> 7)) / 100);
        rng = rng * 1103515245u + 12345u;
        if (P[P_NZ]) x = (x * (128 - P[P_NZ]) + ((int)(rng >> 24) - 128) * 25 / 32 * P[P_NZ]) >> 7;
        int y = (x * e >> 8) * P[P_AMP] / 100 + (i ? 0 : P[P_CLICK]);
        if (P[P_UNI]) y = y * 2 - 100;
        o[i] = (int8_t)(y < -100 ? -100 : y > 100 ? 100 : y);
    }
}
static void thick(int x0, int y0, int x1, int y1, uint8_t c) { vs_gfx_line(x0, y0, x1, y1, c); vs_gfx_line(x0, y0 + 1, x1, y1 + 1, c); }
static void icon_box(int k, const struct row *r, uint32_t now, int x0, int y0, int w, int h)
{
    frame2(x0, y0, w, h, INK);
    if (k == IK_STACK) {                        /* the four layers at their heights */
        const int8_t *s = vs_shape_semis((unsigned)(r[0].v * VS_SHAPES) >> 7);
        for (int i = 0; i < 4; ++i) vs_gfx_rect(x0 + 5 + i * 2, y0 + h - 12 - s[i] * 13 / 24, w - 10 - i * 4 * r[2].v / 127, 2, INK);
        return;
    }
    int8_t pts[64];
    if (k == IK_DIRT) { vs_curve_request(ui.track); (void)vs_curve_read(pts); }
    else if (k == IK_MOTION) for (int i = 0; i < 64; ++i)   /* its slow swell, moving at RATE */
        pts[i] = (int8_t)(vs_gfx_isin(i * 5 + (int)(now * (unsigned)(r[0].v + 4) / 700u)) * r[1].v / 160 + (int)(vs_gfx_rand() % (unsigned)(1 + r[2].v / 6)));
    else if (k == IK_VCO) {                     /* its wave, as high and as loud as it is set */
        const int two = ui.sound_page != 0, lv = two ? r[3].v : 127, f = two ? 8 + r[1].v / 4 : 24;
        for (int i = 0; i < 64; ++i) pts[i] = (int8_t)(vs_vco_point((unsigned)(r[0].v * VS_VCOS) >> 7, (unsigned)(i * f / 8)) * lv / 127);
    } else if (k == IK_WAVE) {                  /* LEAD's second read of the table */
        int p = (int)vs_scan_now() + r[0].v - 64; p = p < 0 ? 0 : p > 127 ? 127 : p;
        for (int i = 0; i < 64; ++i) pts[i] = (int8_t)(vs_wave_point((unsigned)p, (unsigned)i * 2u) * r[3].v / 170);
    } else icon_pts(k, r, now, pts);
    int mid = y0 + h / 2, lx = -1, ly = 0;
    for (int i = 0; i < 64; ++i) {
        int x = x0 + 4 + i * (w - 9) / 63;
        int y = mid - pts[i] * (h / 2 - 5) / 100;
        if (lx >= 0) thick(lx, ly, x, y, INK);
        lx = x; ly = y;
    }
    if (k == IK_OUT) vs_gfx_rect(x0 + 3 + r[1].v * (w - 9) / 127, y0 + h - 4, 3, 2, INK);   /* PAN */
}
static void knob_card(uint32_t now);

/* what the kick takes away, over the last bar: a level that sags at each duck */
static void duck_lane(int x0, int y, int w)
{
    unsigned lane = vs_duck_lane();
    static const uint8_t rel[VS_DK_RELS] = { 1, 2, 3, 4, 6, 8, 12, 16 };      /* RELEASE in 32nds */
    const uint8_t *mp = vs_state()->mparam;
    int len = w * rel[(mp[VS_M_DKREL] * VS_DK_RELS) >> 7] / 32, since = 1 << 20;
    if (vs_running()) for (int s = 15; s >= 0; --s) if (lane >> s & 1u) { since = (16 - s) * w / 16; break; }   /* it wraps */
    for (int x = 0; x < w; ++x, ++since) {
        int s = x * 16 / w;
        if (vs_running() && (lane >> s & 1u) && (x == 0 || (x - 1) * 16 / w != s)) { since = 0; vs_gfx_rect(x0 + x, y + 21, 8, 2, INK); }
        int d = since < len ? 100 - since * 100 / (len ? len : 1) : 0;
        d = d * d / 100 * mp[VS_M_DKDEPTH] / 127;
        vs_gfx_vline(x0 + x, y + d * 16 / 100, 19 - d * 16 / 100, INK);
    }
}

/* --- SEQ: the selected track only --- */
/* A note in its step: solid, its name at the height of its pitch; the
 * DRONE's as lines, one for each layer of its stack */
static void stack_lines(int x, int y, int w, int note, int shape)
{
    if (!shape) shape = (vs_state()->param[VS_DRONE_T][VS_WAVE] * VS_SHAPES) >> 7;
    const int8_t *s = vs_shape_semis((unsigned)shape);
    for (int k = 0; k < 4; ++k) vs_gfx_rect(x, y + 22 - note * 3 / 4 - s[k] * 5 / 8 + (s[k] < 0 ? -2 : 0), w, 3, INK);
}
static void note_cell(int x, int y, int t, int note, int shape)
{
    if (t == VS_DRONE_T) { frame2(x, y, 26, 34, INK); stack_lines(x + 4, y, 22, note, shape); return; }
    char n[6]; vs_note_name((unsigned)t, (unsigned)note, n);
    vs_gfx_rect(x, y, 26, 34, INK);
    vs_gfx_text(x + 13 - vs_gfx_text_width(n, 1) / 2, y + 24 - note * 22 / 15, n, BG, 1);
}
static void held_cell(int x, int y, int t, int note, int shape, int wrapped, int last)
{
    int x0 = wrapped ? x : x - 5, w = wrapped ? 26 : 31, lw = last ? w - 4 : w;
    if (t == VS_DRONE_T) {
        vs_gfx_rect(x0, y, w, 34, BG);
        vs_gfx_rect(x0, y, w, 2, INK); vs_gfx_rect(x0, y + 32, w, 2, INK); if (last) vs_gfx_rect(x + 24, y, 2, 34, INK);
        stack_lines(x0, y, lw, note, shape);
    } else { vs_gfx_rect(x0, y, w, 34, INK); vs_gfx_rect(x0, y + 27 - note * 22 / 15, lw, 2, BG); }
}
static int covered(const struct vs_pattern *p, int t, int st)   /* an earlier note is still held here */
{
    for (int k = 1; k <= st; ++k)
        if (p->steps[t][st - k] & VS_STEP_ON) { int l = p->ext[t][st - k] & 31; return l == 31 || k <= l; }
    return 0;
}
static void draw_seq(uint32_t now)
{
    struct vs_state *s = vs_state();
    struct vs_pattern *p = pat();
    int t = ui.track, len = track_len(t), muted = s->mute >> t & 1;
    char b[40], n[8];
    scopy(b, "PAT ", sizeof b); sint(n, s->current + 1, 2); scat(b, n, sizeof b);
    if (vs_pattern_pending() != 0xff && ((now / 200) & 1)) {
        scat(b, ">", sizeof b); sint(n, (int)vs_pattern_pending() + 1, 2); scat(b, n, sizeof b);
    }
    scat(b, "   STEPS ", sizeof b); sint(n, ui.step_page * 16 + 1, 1); scat(b, n, sizeof b);
    scat(b, "-", sizeof b); sint(n, ui.step_page * 16 + 16, 1); scat(b, n, sizeof b);
    {   unsigned se, sb; vs_song_status(&se, &sb);
        if (se != 0xffu) { scat(b, "  S", sizeof b); sint(n, (int)se + 1, 1); scat(b, n, sizeof b);
                           scat(b, ".", sizeof b); sint(n, (int)sb + 1, 1); scat(b, n, sizeof b); } }
    top(b, now);

    /* the track, big; it flares (inverts) on a hit */
    int hit = !muted && hit_flash(t, now);
    int nw = 40 + vs_gfx_text_bold_width(vs_track_name((unsigned)t), 4);
    if (hit) vs_gfx_rect(0, 18, nw, 40, INK);
    sint(n, t + 1, 1);
    vs_gfx_text_bold(4, 24, n, hit ? BG : INK, 4);
    vs_gfx_text_bold(36, 24, vs_track_name((unsigned)t), hit ? BG : INK, 4);
    if (hit) banner_rot(18, 58, nw);
    if (ui.solo >> t & 1u) chip(VS_W - 4 - vs_gfx_text_bold_width("SOLO", 2) - 6, 26, "SOLO", 1, 2);
    else if (muted) chip(VS_W - 4 - vs_gfx_text_bold_width("MUTED", 2) - 6, 26, "MUTED", 1, 2);
    else {
        scopy(b, "TRACK ", sizeof b); sint(n, t + 1, 1); scat(b, n, sizeof b); scat(b, "/3", sizeof b);
        bold_right(VS_W - 4, 28, b, INK, 1);
        scopy(b, "LEN ", sizeof b); sint(n, len, 1); scat(b, n, sizeof b);
        bold_right(VS_W - 4, 42, b, INK, 1);
    }
    dotted(0, 60, VS_W);

    unsigned pos = vs_track_position((unsigned)t);
    uint64_t locked = 0;
    for (int k = 0; k < VS_LOCKS; ++k) {
        const struct vs_lock *l = &s->lock[s->current][k];
        if (l->step < VS_MAX_STEPS && l->track == t) locked |= (uint64_t)1 << l->step;
    }
    const int cw = 26, ch = 34;
    for (int i = 0; i < 16; ++i) {
        int st = ui.step_page * 16 + i, x = 6 + (i & 7) * 29, y = 72 + (i >> 3) * 58;
        if ((i & 3) == 0) { sint(n, st + 1, 1); vs_gfx_text(x, y + ch + 8, n, INK, 1); }
        if (st >= len) { vs_gfx_rect(x + cw / 2 - 2, y + ch / 2 - 2, 4, 4, INK); continue; }
        uint8_t v = p->steps[t][st];
        if (!(v & VS_STEP_ON) && covered(p, t, st)) goto marks;
        if (v & VS_STEP_ON) {
            int l = (p->ext[t][st] & 31) + 1, note = v >> 4;
            if (l > 31) l = VS_MAX_STEPS;
            for (int k = 1; k < l && st + k < len && k < 64; ++k) {          /* how far it is held */
                int n2 = st + k;
                if (p->steps[t][n2] & VS_STEP_ON) break;
                if (n2 < ui.step_page * 16 || n2 >= ui.step_page * 16 + 16) continue;
                held_cell(6 + (n2 & 7) * 29, 72 + ((n2 & 15) >> 3) * 58, t, note, p->ext[t][st] >> 5, (n2 & 7) == 0,
                          k == l - 1 || n2 == len - 1 || (n2 & 7) == 7 || (p->steps[t][n2 + 1] & VS_STEP_ON));
            }
            note_cell(x, y, t, note, p->ext[t][st] >> 5);
            int r = (int)((v >> 2) & 3u);
            for (int k = 0; k < r; ++k) vs_gfx_rect(x + 4, y + 6 + k * 6, cw - 8, 2, BG);          /* ratchets */
            if (locked >> st & 1u) vs_gfx_rect(x + 3, y + ch - 7, 4, 4, BG);                        /* locks */
            if (v & VS_STEP_ACCENT) vs_gfx_rect(x, y - 6, cw, 3, INK);
        } else {
            frame2(x, y, cw, ch, INK);
        }
    marks:
        if (t != VS_DRONE_T && (p->ext[t][st] >> 5)) {                                              /* a bend: which way, and how far */
            const int bl = vs_bend_level(p->ext[t][st]) * 4;
            thick(x + 5, y + 16 + bl / 2, x + 20, y + 16 - bl / 2, (v & VS_STEP_ON) || covered(p, t, st) ? BG : INK);
        }
        if (vs_running() && (int)pos == st) vs_gfx_rect(x + cw / 2 - 6, y + ch + 3, 13, 3, INK);   /* playhead */
        if (ui.hold_key >= 0 && ui.hold_track == t && ui.hold_step == st) {                       /* the held step */
            vs_gfx_frame(x - 3, y - 3, cw + 6, ch + 6, INK); vs_gfx_frame(x - 2, y - 2, cw + 4, ch + 4, INK);
        }
    }
    if (vs_running()) { vs_gfx_text(4, 191, "KICK", INK, 1); duck_lane(34, 185, 200); }
    else her_words(6, 187, 10, 2, 37, INK, now);              /* she speaks when it is quiet */
    /* which 16 of the 64 */
    for (int pg = 0; pg < 4; ++pg) {
        int x = 6 + pg * 58, used = len - pg * 16;
        if (used < 0) used = 0;
        if (used > 16) used = 16;
        vs_gfx_frame(x, 211, 54, 7, INK);
        if (pg == ui.step_page) vs_gfx_rect(x, 211, 54, 7, INK);
        else if (used) vs_gfx_rect(x + 2, 213, used * 50 / 16, 3, INK);
    }
    knob_card(now);
    {   /* EDIT, ARP or a step held: what it does with the others */
        const char *l1 = 0, *l2 = 0;
        if (ui.prev_buttons >> VS_B_EDIT & 1u) { l1 = "EDIT +  OCT-: CLEAR TRACK"; l2 = "SEQ: CLEAR ALL  OCT+: COPY  BLACK: MUTE"; }
        else if (ui.prev_buttons >> VS_B_ARP & 1u) { l1 = "ARP +  STEP: RATCHET"; l2 = "BLACK KEY: SOLO (AGAIN: UNSOLO)"; }
        else if (ui.hold_key >= 0) { l1 = "TAP OTHER STEPS: PASTE THIS ONE"; l2 = t == VS_DRONE_T ? "K4 NOTE  MAIN: LENGTH  BLACK: STACK" : "KNOBS LOCK  K4 NOTE  MAIN LEN  OCT BEND"; }
        if (l1) {
            vs_gfx_rect(0, 196, VS_W, 28, INK);
            vs_gfx_text_center(VS_W / 2, 200, l1, BG, 1);
            vs_gfx_text_center(VS_W / 2, 212, l2, BG, 1);
        }
    }
    const char *turned = ui.hold_key < 0 && ui.knob_focus < 4 && ui.knob_at && now - ui.knob_at < 2500u ? help_sound(t, quick_p(t, ui.knob_focus)) : 0;
    bottom(now, turned ? turned : ui.live ? "THE GRID FOLLOWS THE PLAYHEAD" : t == VS_DRONE_T ? "K1 DRV K2 CUT K3 REL K4 TUNE  HOLD EDIT" : "K1 DRV K2 CUT K3 DEC K4 TUNE  HOLD EDIT");
}

/* --- PUNCH: a lane of BLOOM, ENTOMB and DROWN under the pattern, one bar long --- */
static void draw_punch(uint32_t now)
{
    static const char *const names[3] = { "BLOOM", "ENTOMB", "DROWN" };
    struct vs_state *s = vs_state();
    unsigned lane = vs_lane_now(), at = lane >> 4;
    char b[28], n[4];
    scopy(b, "PAT ", sizeof b); sint(n, s->current + 1, 2); scat(b, n, sizeof b); scat(b, "   PUNCH-IN LANE", sizeof b);
    top(b, now);
    for (int r = 0; r < 3; ++r) {
        int y = 24 + r * 64;
        chip(4, y, names[r], r == ui.punch_row, 2);
        for (int i = 0; i < 16; ++i) {
            int x = 5 + i * 14 + (i >> 2) * 2;
            if (s->punch[s->current][r * 2 + (i >> 3)] >> (i & 7) & 1u) vs_gfx_rect(x, y + 26, 12, 22, INK);
            else frame2(x, y + 26, 12, 22, INK);
            if (lane && (int)at == i) vs_gfx_rect(x, y + 51, 12, 3, INK);   /* the playhead */
        }
    }
    bottom(now, "PUNCH KEY: ROW  KEYS: STEPS");
}

/* The footer when there is nothing to tell: She Who Weeps's line,
 * crawling past like a ticker. */
static void bottom_her(uint32_t now)
{
    if (ui.live || ui.keys || ((int32_t)(ui.notice_until - now) > 0 && ui.notice[0])) { const char *h = knob_help(); bottom(now, h ? h : ui.keys ? "REC + PLAY: RECORD  LFO: ACCENT" : ""); return; }
    if (knob_help()) { bottom(now, knob_help()); return; }
    int speaking;
    const char *say = she_says(now, &speaking);
    if (say == her_talk(now)) { bottom(now, say); return; }      /* talking: each line stands still */
    char line[80]; int n = 0;
    for (const char *p = say; *p && n < 78; ++p) line[n++] = *p == '\n' ? ' ' : *p;
    line[n] = 0;
    vs_gfx_rect(0, 224, VS_W, 16, BG);
    vs_gfx_hline(0, 224, VS_W, INK);
    int w = vs_gfx_text_width(line, 1) + 60;
    int x = VS_W - (int)((now / 25u) % (unsigned)(w + VS_W));
    vs_gfx_text(x, 229, line, INK, 1);
}

/* Her eyes, at the right end of a red banner: shut and weeping. They open
 * when the kick lands, and while CUdGEL's character talks to her. */
static void banner_eyes(int x0, int y0, int y1, int shake, uint32_t now)
{
    for (int e = 0; e < 2; ++e) {
        int x = x0 + e * 24 + (shake ? (int)(vs_gfx_rand() % 3u) - 1 : 0), y = y0 + 6;
        if (ducked() || listening(now)) { vs_gfx_rect(x, y, 18, 9, BG); vs_gfx_rect(x + 6, y + 2, 5, 5, INK); }
        else {
            for (int i = 0; i < 18; ++i) vs_gfx_rect(x + i, y + 7 - (i - 9) * (i - 9) / 20, 1, 2, BG);
            for (int k = 0; k < 4; ++k) vs_gfx_rect(x + 2 + k * 4, y + 9 - (k == 0 || k == 3), 1, 3, BG);
        }
        int room = y1 - (y + 13), tear = 2 + (int)((now / 70u + (unsigned)e * 5u) % 9u);
        vs_gfx_rect(x + 8, y + 13, 2, tear < room ? tear : room, BG);
    }
}

/* --- the category pages: sound, FX and GLOBAL ---
 * One category at a time, named big; only its four parameters, one row per
 * knob (K1-K4 turn them directly); the row turned last is inverted. ENV (FX)
 * and OCT+ step to the next category, OCT- back. */

static void category(const char *head, const char *group, int gi, int gn, const struct row *r, int icon, uint32_t now)
{
    top(head, now);
    int bw = icon >= 0 ? 184 : VS_W;                     /* the category, as a solid band */
    vs_gfx_rect(0, 18, bw, 30, INK);
    /* where it sits among the categories, as 4/9 beside the eyes; the name
     * drops to the smaller size when it would reach the number */
    int room = bw - 60;
    if (gn > 1) {
        char n[8], m[4];
        sint(n, gi + 1, 1); scat(n, "/", sizeof n); sint(m, gn, 1); scat(n, m, sizeof n);
        bold_right(bw - 52, 27, n, BG, 1);
        room = bw - 88;
    }
    int big = vs_gfx_text_bold_width(group, 3) <= room;
    vs_gfx_text_bold(6, big ? 22 : 26, group, BG, big ? 3 : 2);
    banner_eyes(bw - 48, 18, 48, 0, now);
    banner_rot(18, 48, bw);
    if (icon >= 0) icon_box(icon, r, now, 190, 18, 46, 30);
    vs_gfx_text(4, 52, gn > 1 ? (ui.view == VIEW_LFO ? "LFO/OCT: OTHER LFO" : "ENV/OCT: NEXT GROUP") : "", INK, 1);
    bold_right(VS_W - 4, 52, "K1-K4 TURN", INK, 1);
    for (int k = 0; k < 4; ++k) {
        int y = 63 + k * 40, on = ui.knob_focus == k;
        uint8_t fg = on ? BG : INK;
        if (on) vs_gfx_rect(0, y - 1, VS_W, 39, INK);
        else if (k) dotted(0, y - 2, VS_W);
        char kn[3] = { 'K', (char)('1' + k), 0 };
        vs_gfx_text(4, y + 5, kn, fg, 1);
        int nx = vs_gfx_text_bold(20, y + 2, r[k].name, fg, 2) + 6;
        if (r[k].locked) nx += chip(nx, y + 2, r[k].locked == 1 ? "LOCK" : "HELD", r[k].locked == 1, 1) + 4;
        int sc = vs_gfx_text_bold_width(r[k].value, 3) <= VS_W - 4 - nx ? 3 : 2;
        bold_right(VS_W - 4, y + (sc == 3 ? 0 : 2), r[k].value, fg, sc);
        bar(20, y + 27, VS_W - 24, 6, r[k].v, r[k].max, fg);
    }
    bottom_her(now);
}

/* --- the pages with a picture across them: the effects and LINK --- */
static void picture_page(const char *head, const char *group, int gi, int gn, const struct row *r, const char *foot, uint32_t now)
{
    top(head, now);
    vs_gfx_rect(0, 18, VS_W, 30, INK);
    vs_gfx_text_bold(6, 22, group, BG, 3);
    if (gn > 1) { char n[8], m[4]; sint(n, gi + 1, 1); scat(n, "/", sizeof n); sint(m, gn, 1); scat(n, m, sizeof n); bold_right(VS_W - 54, 27, n, BG, 1); }
    banner_eyes(VS_W - 48, 18, 48, 0, now);
    banner_rot(18, 48, VS_W);
    for (int k = 0; k < 4; ++k) {
        int y = 122 + k * 25, on = ui.knob_focus == k;
        uint8_t c = on ? BG : INK;
        if (on) vs_gfx_rect(0, y - 1, VS_W, 24, INK); else if (k) dotted(0, y - 2, VS_W);
        char kn[3] = { 'K', (char)('1' + k), 0 };
        vs_gfx_text(4, y + 6, kn, c, 1);
        int nx = vs_gfx_text_bold(20, y + 3, r[k].name, c, 2) + 6;
        if (r[k].locked == 1) vs_gfx_text_bold(nx, y + 7, "LOCK", c, 1);
        bold_right(VS_W - 4, y + 3, r[k].value, c, 2);
        int w = VS_W - 24, f = r[k].max > 0 ? r[k].v * w / r[k].max : 0;
        vs_gfx_hline(20, y + 21, w, c); vs_gfx_rect(20, y + 20, f > w ? w : f, 3, c);
    }
    if (foot) bottom(now, foot); else bottom_her(now);
}
/* LEAD's TABLE and SCAN pages: the table's eight waves on the left, the first
 * at the bottom, and 16 steps on the right, each as high as the place in the
 * table it plays. The heavy wave is the one sounding now. */
#define TABLE_Y(pos) (110 - (int)(pos) * 49 / 127)
static void table_wave(int pos, int h, int heavy)
{
    int ly = 0, y0 = TABLE_Y(pos), x0 = 4 + pos * 14 / 127;
    for (int x = 0; x < 82; ++x) {
        int y = y0 - vs_wave_point((unsigned)pos, (unsigned)(x * 64 / 82)) * h / 90;
        if (heavy && x < 80) { const int yn = y0 - vs_wave_point((unsigned)pos, (unsigned)((x + 2) * 64 / 82)) * h / 90; vs_gfx_rect(x0 + x + 2, yn - 4, 1, 10, BG); }
        if (x) { if (heavy) { thick(x0 + x - 1, ly, x0 + x, y, INK); vs_gfx_line(x0 + x - 1, ly - 1, x0 + x, y - 1, INK); } else vs_gfx_line(x0 + x - 1, ly, x0 + x, y, INK); }
        ly = y;
    }
}
static void draw_table(void)
{
    const struct vs_state *s = vs_state();
    const uint8_t *st = s->pattern[s->current].steps[VS_LEAD_T];
    int run = vs_running(), len = track_len(VS_LEAD_T), at = (int)vs_track_position(VS_LEAD_T), pos = run || vs_track_activity(VS_LEAD_T) ? (int)vs_scan_now() : s->param[VS_LEAD_T][VS_SUB];
    for (int w = VS_WAVES - 1; w >= 0; --w) table_wave(w * 127 / (VS_WAVES - 1), 6, 0);
    table_wave(pos, 11, 1);
    for (int i = 0; i < 16; ++i) {
        int k = ui.step_page * 16 + i, x = 109 + i * 8 + (i >> 2), here = run && k == at;
        if (k >= len) break;
        int y = TABLE_Y(vs_scan_step(s->current, (unsigned)k)), own = vs_lock_get(s->current, (unsigned)k, VS_LEAD_T, VS_SUB) >= 0;
        if (here) { vs_gfx_rect(x, 116, 7, 3, INK); dotted(100, TABLE_Y(pos), x - 100); }
        if (st[k] & VS_STEP_ON) {                             /* a note: a block on a stem; its own place: hollow */
            vs_gfx_rect(x + 3, y, 1, 113 - y, INK); vs_gfx_rect(x, y - 3, 7, 6, INK);
            if (own) vs_gfx_rect(x + 2, y - 1, 3, 2, BG);
        } else vs_gfx_rect(x + 1, y - 1, 5, 1, INK);
        if (ui.hold_key >= 0 && ui.hold_step == k) vs_gfx_frame(x - 2, y - 5, 11, 10, INK);
    }
}
static void draw_sound(uint32_t now)
{
    struct vs_state *s = vs_state();
    const char *group = vs_sound_page((unsigned)ui.track, (unsigned)ui.sound_page);
    char head[24]; scopy(head, vs_track_name((unsigned)ui.track), sizeof head);
    scat(head, "  SYNTH", sizeof head);
    struct row r[4];
    for (int k = 0; k < 4; ++k) {
        int p = SOUND_P(k), val = s->param[ui.track][p];
        r[k].locked = 0;
        if (ui.hold_key >= 0 && ui.hold_track == ui.track) {
            int lv = vs_lock_get(s->current, (unsigned)ui.hold_step, (unsigned)ui.track, (unsigned)p);
            if (lv >= 0) { val = lv; r[k].locked = 1; } else r[k].locked = 2;   /* held: turning locks it */
        }
        r[k].name = vs_param_label((unsigned)ui.track, (unsigned)p);
        vs_value_format((unsigned)ui.track, (unsigned)p, val, r[k].value);
        r[k].v = val; r[k].max = 127;
    }
    if (ui.track == VS_LEAD_T && ui.sound_page < 2) {
        const char *h = knob_help();
        picture_page(head, group, ui.sound_page, N_SOUND, r, ui.hold_key >= 0 && !ui.sound_page ? "K3: THIS STEP'S OWN PLACE" : h ? h : "HOLD A STEP: SET ITS OWN PLACE", now);
        draw_table();
        return;
    }
    category(head, group, ui.sound_page, N_SOUND, r, ui.sound_page < 3 ? page_icon[ui.track][ui.sound_page] : rest_icon[ui.sound_page - 3], now);
}

static int bay(int x, int y) { static const uint8_t b[16] = { 0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5 }; return b[(y & 3) * 4 + (x & 3)]; }
/* The TANK: a vessel. Its level is the tail ringing in it now, DENSE its
 * thickness, WANDER its swell, DRIVE what tears its surface. */
static int tank_level(void) { int v = (int)vs_tank_view() * 340, q = 0; while ((q + 1) * (q + 1) <= v) ++q; return q > 255 ? 255 : q; }   /* quiet tails still show */
static void draw_tank(int x0, int y0, int w, int h, int level, uint32_t now)
{
    const uint8_t *mp = vs_state()->mparam;
    unsigned pf = vs_perf_now();
    int still = (pf & VS_PERF_ENTOMB) != 0, wob = still ? 0 : 10 + mp[VS_M_WANDER], drive = mp[VS_M_NODE] < 32 || still ? 0 : mp[VS_M_TDRIVE];
    vs_gfx_rect(x0, y0 - 4, 2, h + 4, INK); vs_gfx_rect(x0 + w - 2, y0 - 4, 2, h + 4, INK); vs_gfx_rect(x0, y0 + h - 2, w, 2, INK);
    vs_gfx_rect(x0 - 4, y0 - 4, 4, 2, INK); vs_gfx_rect(x0 + w, y0 - 4, 4, 2, INK);
    if (still) vs_gfx_rect(x0 - 4, y0 - 4, w + 8, 4, INK);                        /* the lid */
    int yb = y0 + h - 2, base = level * (h - 6) / 255, t = (int)(now / 14u);
    for (int x = x0 + 2; x < x0 + w - 2; ++x) {
        int s = (vs_gfx_isin(x * 3 + t) * wob + vs_gfx_isin(x * 7 - t * 2) * wob / 2) / 1400 * (base + 4) / (h / 2 + 4);
        if (drive > 30 && base > 2) { s += (int)(vs_gfx_rand() % 8u) * (drive - 30) / 130; if ((x + t) % 23 < 2) s += (drive - 30) / 9; }
        int ys = yb - base - s;
        ys = ys < y0 ? y0 : ys > yb ? yb : ys;
        for (int y = ys; y < yb; ++y) if (y < ys + 3 || 3 + mp[VS_M_DENSE] / 14 + (y - ys) * 16 / h > bay(x, y)) vs_gfx_pixel(x, y, INK);
    }
    if (base > 10) for (int l = 0; l < 8; ++l) {                                 /* its eight lines, ringing */
        int bx = x0 + 12 + l * (w - 28) / 7, up = still ? l * 5 % base : (int)((now / 26u + (unsigned)l * 37u) % (unsigned)base);
        if (up > base - 7) continue;
        vs_gfx_frame(bx - 1, yb - 8 - up, 7, 7, BG); vs_gfx_rect(bx + 1, yb - 6 - up, 3, 3, INK); vs_gfx_frame(bx, yb - 7 - up, 5, 5, BG);
    }
}
static void draw_fx(uint32_t now)
{
    struct vs_state *s = vs_state();
    struct row r[4];
    for (int k = 0; k < 4; ++k) {
        int p = ui.fx_page * 4 + k;
        r[k].name = vs_mparam_name((unsigned)p); vs_mparam_format((unsigned)p, r[k].value);
        r[k].v = s->mparam[p]; r[k].max = 127; r[k].locked = 0;
    }
    static const char *const foot[N_FX] = { "FX/OCT: NEXT GROUP", "BLACK 9 BLOOM  10 ENTOMB  11 DROWN", "CLEAN - GRIT - FOLD - RUST", 0, 0 };
    const char *f = foot[ui.fx_page];
    if (ui.fx_page == 3) f = vs_linked() ? "THE KICK COMES FROM CUdGEL" : s->mparam[VS_M_DKFROM] < 24 ? "ALONE: EVERY BEAT DUCKS" : "WAITS FOR THAT DRUM, OVER MIDI";
    if (knob_help()) f = knob_help();
    picture_page("FX", fx_pages[ui.fx_page], ui.fx_page, N_FX, r, f, now);
    const uint8_t *mp = s->mparam;
    if (ui.fx_page == 1 || ui.fx_page == 2) draw_tank(10, 58, 220, 58, tank_level() * (255 - (int)vs_duck_view() * mp[VS_M_DKTANK] / 200) / 255, now);
    else if (ui.fx_page == 0) {                              /* the three voices */
        for (int v = 0; v < 3; ++v)
            for (int x = 0, ly = 0; x < 224; ++x) {
                int y = 84 + v * (127 - mp[VS_M_CHWIDTH]) / 30 + (vs_gfx_isin(x * 2 + v * 85 + (int)(now * (unsigned)(mp[VS_M_CHRATE] + 8) / 1400u)) * mp[VS_M_CHDEPTH] / 5 + vs_gfx_isin(x * 5 + v * 40) * 4) / 127;
                if (x) { vs_gfx_line(7 + x, ly, 8 + x, y, INK); vs_gfx_line(7 + x, ly + 1, 8 + x, y + 1, INK); vs_gfx_line(7 + x, ly + 2, 8 + x, y + 2, INK); }
                ly = y;
            }
    } else if (ui.fx_page == 3) {                            /* four beats of it */
        static const uint8_t rel[VS_DK_RELS] = { 7, 14, 21, 28, 42, 56, 84, 112 };
        int len = rel[(mp[VS_M_DKREL] * VS_DK_RELS) >> 7];
        for (int x = 0; x < 224; ++x) {
            int e = x % 56 < len ? 100 - x % 56 * 100 / len : 0, y = 58 + e * e / 100 * mp[VS_M_DKDEPTH] / 127 * 50 / 100;
            for (int yy = y; yy < 114; ++yy) if (yy < y + 3 || bay(x, yy) < 7) vs_gfx_pixel(8 + x, yy, INK);
        }
        for (int k = 0; k < 4; ++k) vs_gfx_rect(8 + k * 56, 58, ducked() ? 9 : 5, 56, INK);
    } else {                                                 /* OUTPUT: how loud it is */
        int pk = (int)vs_output_peak() * 224 / 255;
        frame2(8, 66, 224, 40, INK);
        for (int x = 0; x < pk; ++x) for (int y = 70; y < 102; ++y) if (x < 150 || bay(x, y) < 26 - x / 10) vs_gfx_pixel(8 + x, y, INK);
    }
}
/* --- BEND (SEQ three times): each step's bend, and the pitch sliding between them --- */
static void draw_bend(uint32_t now)
{
    struct vs_state *s = vs_state();
    const struct vs_pattern *p = pat();
    const int t = ui.track, drone = t == VS_DRONE_T, range = s->bend[t][0];
    struct row r[4] = { { "BEND", "", (ui.brush + 3), 6, 0 }, { "RANGE", "", range, 24, 0 }, { "SLIDE", "", s->bend[t][1], 127, 0 }, { "TRACK", "", t, 2, 0 } };
    bend_text(r[0].value, t, ui.brush, sizeof r[0].value); bend_text(r[1].value, t, 3, sizeof r[1].value);
    sint(r[2].value, s->bend[t][1], 1); scopy(r[3].value, vs_track_name((unsigned)t), sizeof r[3].value);
    const char *h = knob_help();
    picture_page("PITCH BENDS", "BEND", 0, 1, r, h ? h : drone ? "HOLD OCT+ OR OCT- TO BEND IT" : "WHITE KEYS: BEND A STEP  HOLD OCT: PLAY", now);
    dotted(0, 85, VS_W);
    for (int i = 0; i < 16 && !drone; ++i) {
        const int k = ui.step_page * 16 + i, x = i * 15;
        if (k >= track_len(t)) break;
        const int y = 84 - vs_bend_level(p->ext[t][k]) * 10;
        vs_gfx_rect(x + 1, y < 84 ? y : 85, 13, y < 84 ? 85 - y : y - 84, INK);
        vs_gfx_rect(x + 1, y, 13, 3, INK);
        if (p->steps[t][k] & VS_STEP_ON) vs_gfx_rect(x + 5, 53, 5, 3, INK);                  /* the notes, along the top */
        if (vs_running() && (int)vs_track_position((unsigned)t) == k) vs_gfx_rect(x + 1, 116, 13, 3, INK);
    }
    const int y = 84 - vs_bend_now((unsigned)t) * 30 / (range << 8);                         /* the pitch now */
    if (y != 84) for (int x = 0; x < VS_W; x += 6) vs_gfx_rect(x, y < 52 ? 52 : y > 115 ? 115 : y, 3, 2, INK);
}
/* --- LINK (GLO twice): what it takes from CUdGEL --- */
static void draw_link(uint32_t now)
{
    struct vs_state *s = vs_state();
    int on = vs_linked();
    struct row r[4] = { { "CLOCK", "", 0, 1, 0 }, { "PATTERN", "", 0, 1, 0 }, { "DUCK", "", 0, 127, 0 }, { "MOVES", "", 0, 1, 0 } };
    static const uint8_t bit[4] = { VS_LINK_CLOCK, VS_LINK_PATTERN, 0, VS_LINK_MOVES };
    static const char *const yes[4] = { "CUdGEL", "FOLLOW", "", "SHARED" };
    for (int k = 0; k < 4; ++k) if (k != 2) { r[k].v = (s->link & bit[k]) != 0; scopy(r[k].value, r[k].v ? yes[k] : "OWN", sizeof r[k].value); }
    vs_mparam_format(VS_M_DKFROM, r[2].value); r[2].v = s->mparam[VS_M_DKFROM];
    int w = vs_clock_wobble(); char say[28] = "CLOCK WOBBLE, MS: ";
    if (w >= 0) sint(say + 18, w, 1);
    picture_page(on ? "LINK   CONNECTED" : "LINK   ALONE", on ? "LINKED" : "ALONE", 0, 1, r,
                 w >= 0 ? say : on ? "IT HEARS CUdGEL" : "ON CUdGEL: HOLD EDIT, PRESS GLO", now);
    vs_gfx_rect(12, 64, 78, 42, INK); vs_gfx_text_bold(21, 81, "CUdGEL", BG, 1); vs_gfx_rect(18, 70, 66, 2, BG);
    frame2(150, 64, 78, 42, INK); vs_gfx_text_bold(159, 81, "IKLwA", INK, 1);
    if (on) {
        vs_gfx_rect(90, 83, 60, 4, INK);
        for (int i = 0; i < 4; ++i) { int x = 92 + (int)((now / 12u + (unsigned)i * 14u) % 54u), big = ducked() && !i; vs_gfx_rect(x, big ? 74 : 80, 5, big ? 22 : 10, INK); }
    } else for (int x = 92; x < 148; x += 8) vs_gfx_rect(x, 84, 3, 2, INK);
}

static void draw_glo(uint32_t now)
{
    struct vs_state *s = vs_state();
    static const char *const n[4] = { "TEMPO", "SWING", "LENGTH", "PATTERN" };
    struct row r[4];
    for (int k = 0; k < 4; ++k) { r[k].name = n[k]; r[k].max = 127; r[k].locked = 0; }
    sint(r[0].value, s->mparam[VS_M_TEMPO], 1); r[0].v = s->mparam[VS_M_TEMPO] - 40; r[0].max = 210;
    vs_mparam_format(VS_M_SWING, r[1].value); r[1].v = s->mparam[VS_M_SWING];
    r[2].v = track_len(ui.track); sint(r[2].value, r[2].v, 1); r[2].max = 64;
    int pv = vs_pattern_pending() != 0xff ? (int)vs_pattern_pending() : s->current;
    sint(r[3].value, pv + 1, 2); r[3].v = pv; r[3].max = 15;
    if (vs_pattern_pending() != 0xff && ((now / 200) & 1)) scopy(r[3].value, "--", sizeof r[3].value);
    char hd[20] = "GLOBAL";                      /* the raw battery reading, for calibrating the icon */
    if (ui.bat16) { char n[6]; scopy(hd, "GLOBAL  BATT ", sizeof hd); sint(n, ui.bat16 / 16, 1); scat(hd, n, sizeof hd); }
    category(hd, "GLOBAL", 0, 1, r, -2, now);
}

/* --- CORRUPT (SCL): the selected track, rotting a key at a time --- */
static void glitch_rows(int y0, int y1, int n, int amp)   /* slice and shove a few rows */
{
    for (int k = 0; k < n; ++k) {
        int y = y0 + (int)(vs_gfx_rand() % (unsigned)(y1 - y0)), h = 1 + (int)(vs_gfx_rand() % 4u);
        int dx = (int)(vs_gfx_rand() % (unsigned)(2 * amp + 1)) - amp;
        for (int r = y; r < y + h && r < y1; ++r) {
            /* in place, from the side it moves towards */
            for (int i = 0; i < VS_W; ++i) { const int x = dx > 0 ? VS_W - 1 - i : i, sx = x - dx; vs_gfx_pixel(x, r, (uint8_t)vs_gfx_get(sx < 0 ? 0 : sx >= VS_W ? VS_W - 1 : sx, r)); }
        }
    }
}
static void draw_corrupt(uint32_t now)
{
    struct vs_state *s = vs_state();
    const uint8_t *st = s->pattern[s->current].steps[ui.track];
    int len = track_len(ui.track), fresh = (int)(now - ui.cr_at) < 600 ? 600 - (int)(now - ui.cr_at) : 0;
    int live = ui.cr_key >= 0 && ui.cr_track == ui.track;
    top("CORRUPT", now);
    /* the title: black band, the word in red, static creeping in */
    vs_gfx_rect(0, 18, VS_W, 38, INK);
    vs_gfx_text_bold(8, 23, "CORRUPT", BG, 4);
    for (int i = 0; i < 40 + fresh / 4; ++i) vs_gfx_pixel((int)(vs_gfx_rand() % VS_W), 18 + (int)(vs_gfx_rand() % 38u), BG);
    banner_eyes(190, 20, 56, fresh, now);                    /* her eyes, shut to it */
    glitch_rows(18, 56, 1 + fresh / 100, 3 + fresh / 60);
    /* the track and how far gone it is */
    int rot = 0;
    for (int i = 0; i < len; ++i) if (live && st[i] != ui.cr_undo[i]) ++rot;
    char b[40], n[4];
    sint(n, ui.track + 1, 1); scopy(b, n, sizeof b); scat(b, " ", sizeof b); scat(b, vs_track_name((unsigned)ui.track), sizeof b);
    vs_gfx_text_bold(4, ui.track == VS_DRONE_T ? 64 : 60, b, INK, ui.track == VS_DRONE_T ? 2 : 3);
    /* what just happened, and what the next key does */
    if (live) {
        scopy(b, "KEY ", sizeof b); sint(n, ui.cr_key + 1, 1); scat(b, n, sizeof b);
        scat(b, ": ", sizeof b); sint(n, rot, 1); scat(b, n, sizeof b); scat(b, " STEPS", sizeof b);
        bold_right(VS_W - 4, 60, b, INK, 1);
        scopy(b, "KEY ", sizeof b); sint(n, ui.cr_key + 1, 1); scat(b, n, sizeof b); scat(b, " AGAIN: UNDO", sizeof b);
        bold_right(VS_W - 4, 72, b, INK, 1);
    } else {
        bold_right(VS_W - 4, 60, "PRESS ANY", INK, 1);
        bold_right(VS_W - 4, 72, "WHITE KEY", INK, 1);
    }
    /* the steps: rotten ones in a checker, the playhead under */
    unsigned pos = vs_track_position((unsigned)ui.track);
    int page = (int)pos / 16 * 16;
    for (int i = 0; i < 16; ++i) {
        int x = 6 + (i & 7) * 29, y = 94 + (i >> 3) * 30, k = page + i;
        if (k >= len) { dotted(x, y + 10, 26); continue; }
        int hit = st[k] & VS_STEP_ON, bad = live && st[k] != ui.cr_undo[k];
        if (bad) {
            for (int yy = 0; yy < 22; ++yy) for (int xx = 0; xx < 26; ++xx)
                if (((xx >> 1) + (yy >> 1) + (int)(now / 90u)) & 1) vs_gfx_pixel(x + xx, y + yy, INK);
            if (hit) vs_gfx_rect(x + 7, y + 6, 12, 10, INK);
            else vs_gfx_rect(x + 7, y + 6, 12, 10, BG);
        } else if (hit) vs_gfx_rect(x, y, 26, 22, INK);
        else frame2(x, y, 26, 22, INK);
        if ((unsigned)k == pos && vs_running()) vs_gfx_rect(x, y + 24, 26, 3, INK);
    }
    /* the knobs */
    static const char *const nm[3] = { "TRACK", "STEPS", "MODE" };
    for (int r = 0; r < 3; ++r) {
        int y = 156 + r * 22, sel = ui.knob_focus == r;
        if (sel) vs_gfx_rect(0, y - 2, VS_W, 21, INK);
        uint8_t c = sel ? BG : INK;
        char kn[3] = { 'K', (char)('1' + r), 0 };
        vs_gfx_text(4, y + 4, kn, c, 1);
        vs_gfx_text_bold(20, y + 1, nm[r], c, 2);
        if (r == 0) scopy(b, vs_track_name((unsigned)ui.track), sizeof b);
        else if (r == 1) sint(b, ui.cr_amount, 1);
        else scopy(b, cr_modes[ui.cr_mode], sizeof b);
        bold_right(VS_W - 4, y + 1, b, c, 2);
        if (r == 1) for (int i = 0; i < 16; ++i)               /* AMOUNT as 16 teeth */
            vs_gfx_rect(110 + i * 5, y + (i < ui.cr_amount ? 3 : 11), 3, i < ui.cr_amount ? 12 : 4, c);
    }
    if (fresh) glitch_rows(56, 222, fresh / 50, fresh / 25);
    /* what the mode does, in plain words */
    static const char *const what[7] = { "ALL: A BIT OF EVERYTHING", "DRIFT: HITS SLIDE A STEP", "SLIP: NOTES SLIP UP/DOWN",
        "STUTTER: HITS ROLL 2-4X", "ERASE: HITS VANISH", "SPAWN: NEW HITS GROW", "ACCENT: ACCENTS FLIP" };
    bottom(now, what[ui.cr_mode % 7]);
}

/* --- KEYS (a tap of EDIT): the white keys play the track in key and scale --- */
static void draw_key(uint32_t now)
{
    static const char *const nn[13] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "--" };
    unsigned k = vs_key_step(0), sc = vs_scale_step(0);
    struct row r[4];
    char band[24];
    scopy(band, k < 12 ? nn[k] : "", sizeof band); if (k < 12) scat(band, " ", sizeof band);
    scat(band, vs_scale_name(sc), sizeof band);
    r[0].name = "KEY"; scopy(r[0].value, k < 12 ? nn[k] : "TUNE", sizeof r[0].value); r[0].v = (int)k; r[0].max = 12;
    r[1].name = "SCALE"; scopy(r[1].value, vs_scale_name(sc), sizeof r[1].value); r[1].v = (int)sc; r[1].max = 8;
    r[2].name = "OCTAVE"; vs_note_name((unsigned)ui.track, 0, r[2].value);
    r[2].v = vs_state()->param[ui.track][VS_TUNE]; r[2].max = 127;
    r[3].name = "TRACK"; scopy(r[3].value, vs_track_name((unsigned)ui.track), sizeof r[3].value); r[3].v = ui.track; r[3].max = 7;
    for (int i = 0; i < 4; ++i) r[i].locked = 0;
    char head[24]; scopy(head, "KEYS  ", sizeof head); scat(head, vs_track_name((unsigned)ui.track), sizeof head);
    category(head, band, 0, 1, r, -2, now);
    vs_gfx_rect(0, 51, VS_W, 10, BG);
    vs_gfx_text(4, 52, "WHITE KEYS PLAY  OCT: OCTAVE", INK, 1);
}

/* --- the grid's knob card: what K1-K4 just changed, big, for a moment --- */
static void knob_card(uint32_t now)
{
    if (!ui.knob_at || now - ui.knob_at > 1200u) return;
    struct vs_state *s = vs_state();
    int k = ui.knob_focus & 3, held = ui.hold_key >= 0;
    int t = held ? ui.hold_track : ui.track;
    char label[12], value[8]; int v = 0, max = 127;
    if (held && k == 3) {                                   /* K4 on a held step: its note */
        int note = pat()->steps[t][ui.hold_step] >> 4;
        unsigned e = pat()->ext[t][ui.hold_step], sh = e >> 5;
        scopy(label, t == VS_DRONE_T ? vs_shape_name(sh ? sh : (unsigned)(s->param[t][VS_WAVE] * VS_SHAPES) >> 7) : "NOTE", sizeof label);
        vs_note_name((unsigned)t, (unsigned)note, value); v = note; max = 15;
    } else {
        int p = quick_p(t, k), val = s->param[t][p];
        if (held) { int lv = vs_lock_get(s->current, (unsigned)ui.hold_step, (unsigned)t, (unsigned)p); if (lv >= 0) val = lv; }
        scopy(label, vs_param_label((unsigned)t, (unsigned)p), sizeof label);
        vs_value_format((unsigned)t, (unsigned)p, val, value); v = val;
    }
    int y0 = held ? 140 : 84, h = held ? 84 : 104;
    vs_gfx_rect(14, y0, 212, h, INK);
    vs_gfx_frame(18, y0 + 4, 204, h - 8, BG);
    char kl[16] = { 'K', (char)('1' + k), ' ', ' ', 0 };
    if (held) {
        char b[20], nb[4]; scopy(b, k == 3 ? "STEP " : "LOCK STEP ", sizeof b); sint(nb, ui.hold_step + 1, 2); scat(b, nb, sizeof b);
        vs_gfx_text_bold(26, y0 + 10, b, BG, 1);
        {   int l = (pat()->ext[t][ui.hold_step] & 31) + 1;
            if (l > 31) scopy(b, "HELD", sizeof b); else { scopy(b, "LENGTH ", sizeof b); sint(nb, l, 1); scat(b, nb, sizeof b); }
            bold_right(214, y0 + 10, b, BG, 1); }
        vs_gfx_text_bold(26, y0 + 24, label, BG, 2);
        bold_right(214, y0 + 20, value, BG, vs_gfx_text_bold_width(value, 4) < 100 ? 4 : 3);
    } else {
        scat(kl, label, sizeof kl);
        vs_gfx_text_bold(26, y0 + 10, kl, BG, 2);
        bold_right(214, y0 + 34, value, BG, vs_gfx_text_bold_width(value, 5) < 188 ? 5 : 3);
    }
    frame2(26, y0 + h - 26, 188, 10, BG);
    int f = v * 188 / max; if (f > 0) vs_gfx_rect(26, y0 + h - 26, f > 188 ? 188 : f, 10, BG);
}

/* --- MIXER (ARP tap): K1 picks, K2 sets. The speckle is what the duck takes. --- */
static void draw_mixer(uint32_t now)
{
    struct vs_state *s = vs_state();
    top("MIXER  LEVELS", now);
    vs_gfx_text(4, 21, "K1 PICK TRACK", INK, 1);
    vs_gfx_text(VS_W - 4 - vs_gfx_text_width("K2 LEVEL", 1), 21, "K2 LEVEL", INK, 1);
    static const char *const nm[3] = { "CHOR", "TANK", "MAIN" };
    static const uint8_t mp[3] = { VS_M_CHRET, VS_M_TRET, VS_M_OUT };
    int duck = (int)vs_duck_view();
    for (int t = 0; t < 6; ++t) {
        int y = 34 + t * 31, sel = t == ui.mix_cur, tr = t < VS_TRACKS;
        int v = tr ? s->param[t][VS_LEVEL] : s->mparam[mp[t - VS_TRACKS]];
        int dk = tr ? duck * s->param[t][VS_DUCK] / 127 : t == 4 ? duck * s->mparam[VS_M_DKTANK] / 127 : 0;
        uint8_t c = sel ? BG : INK;
        if (sel) vs_gfx_rect(0, y, VS_W, 29, INK);
        vs_gfx_text_bold(4, y + 7, tr ? vs_track_name((unsigned)t) : nm[t - VS_TRACKS], c, 2);
        char b[8]; sint(b, v, 1); bold_right(VS_W - 4, y + 7, b, c, 2);
        vs_gfx_frame(76, y + 8, 112, 13, c);
        int f = v * 112 / 127, left = f * (255 - dk) / 255;
        if (left > 0) vs_gfx_rect(76, y + 8, left, 13, c);
        for (int x = left; x < f; ++x) for (int q = 0; q < 13; ++q) if ((x + q) & 1) vs_gfx_pixel(76 + x, y + 8 + q, c);
    }
    bottom_her(now);
}

/* --- LFO (a tap of LFO): the track's two LFOs, one at a time --- */
static void draw_lfo(uint32_t now)
{
    struct vs_state *s = vs_state();
    int t = ui.track, i = ui.lfo_page;
    const uint8_t *l = s->lfo[t][i];
    struct row r[4];
    r[0].name = "DEST";
    if (l[0]) scopy(r[0].value, vs_param_label((unsigned)t, l[0] - 1u), sizeof r[0].value);
    else scopy(r[0].value, "OFF", sizeof r[0].value);
    r[0].v = l[0]; r[0].max = VS_NPARAM;
    r[1].name = "RATE"; scopy(r[1].value, vs_lfo_rate_name(l[1]), sizeof r[1].value); r[1].v = l[1]; r[1].max = VS_LFO_RATES - 1;
    r[2].name = "DEPTH"; { int d = l[2] - 64; char n[6]; sint(n, d < 0 ? -d : d, 1);
        scopy(r[2].value, d > 0 ? "+" : (d < 0 ? "-" : ""), sizeof r[2].value); scat(r[2].value, n, sizeof r[2].value); }
    r[2].v = l[2]; r[2].max = 127;
    r[3].name = "SHAPE"; scopy(r[3].value, vs_lfo_shape_name(l[3]), sizeof r[3].value); r[3].v = l[3]; r[3].max = VS_LFO_SHAPES - 1;
    for (int k = 0; k < 4; ++k) r[k].locked = 0;
    char head[24]; scopy(head, "LFO  ", sizeof head); scat(head, vs_track_name((unsigned)t), sizeof head);
    category(head, i ? "LFO 2" : "LFO 1", i, 2, r, -2, now);
    /* where it is now: a dot riding the DEPTH bar's middle */
    int on = l[0] && l[2] != 64, x = 20 + (VS_W - 24) / 2 + vs_lfo_value((unsigned)t, (unsigned)i) * ((VS_W - 24) / 2 - 4) / 256;
    if (on) { uint8_t c = ui.knob_focus == 2 ? BG : INK; vs_gfx_rect(x - 2, 63 + 2 * 40 + 24, 5, 12, c); }
    if (!((int32_t)(ui.notice_until - now) > 0 && ui.notice[0]) && !ui.live && !ui.keys && !knob_help())
        bottom(now, "LFO/OCT: LFO 1-2  BLACK KEYS: TRACK");
}

/* --- FILES: one slot per row --- */
static void draw_files(uint32_t now)
{
    struct vs_state *s = vs_state();
    static int file_top;
    if (!ui.slots_known) files_refresh();
    char head[20]; scopy(head, ui.bank ? vs_track_name(ui.bank - 1u) : "FILES  OCT: SOUNDS", sizeof head);
    if (ui.bank) scat(head, " SOUNDS", sizeof head);
    top(head, now);
    /* the name, the project's or the sound's, big: K3 moves the box, K4 changes the letter */
    vs_gfx_text_bold(4, 22, "NAME", INK, 1);
    for (int i = 0; i < VS_NAME_LEN; ++i) {
        int x = 38 + i * 16, on = i == ui.name_pos;
        char ch[2] = { file_name()[i], 0 };
        if (on) vs_gfx_rect(x - 1, 19, 15, 22, INK);
        else vs_gfx_hline(x, 40, 13, INK);
        vs_gfx_text_bold(x + 1, 22, ch[0] == ' ' ? (on ? "_" : "") : ch, on ? BG : INK, 2);
    }
    vs_gfx_hline(0, 46, VS_W, INK);
    const int rows = 5, rh = 29, ly = 49;
    if (ui.file_cur < file_top) file_top = ui.file_cur;
    if (ui.file_cur >= file_top + rows) file_top = ui.file_cur - rows + 1;
    for (int r = 0; r < rows; ++r) {
        int i = file_top + r, y = ly + r * rh, sel = i == ui.file_cur;
        uint8_t c = sel ? BG : INK;
        if (sel) vs_gfx_rect(0, y, VS_W, rh - 2, INK);
        char n[4]; sint(n, i + 1, 2);
        vs_gfx_text_bold(4, y + 6, n, c, 2);
        vs_gfx_text_bold(40, y + 6, ui.slot_used[i] ? ui.slot_name[i] : "- - -", c, 2);
        if (i == (ui.bank ? ui.snd_at[ui.bank - 1] - 1 : s->slot)) vs_gfx_rect(VS_W - 14, y + 10, 6, 6, c);
        if (!sel) dotted(0, y + rh - 2, VS_W);
    }
    static const char *const soft[4] = { "1 LOAD", "2 SAVE", "3 CLEAR", "4 NEW" };
    int x = 4;
    for (int k = 0; k < 4; ++k) {
        int armed = ui.confirm_key == k && (int32_t)(ui.confirm_until - now) > 0;
        x += chip(x, 200, k == 3 && ui.bank ? "4 BACK" : soft[k], armed && ((now / 150u) & 1u), 1) + 4;
    }
    bottom(now, "K1 SLOT  K3 MOVE  K4 LETTER  OCT LIST");
}

/* --- SONG (GLO three times) --- */
static void draw_song(uint32_t now)
{
    struct vs_state *s = vs_state();
    unsigned pe, pb; vs_song_status(&pe, &pb);
    top(s->song_on ? (s->song_stop ? "SONG   ON: STOPS" : "SONG   ON: LOOPS") : "SONG   OFF", now);
    const int rows = 6, rh = 30;
    int focus = ui.song_cur;
    if (focus < ui.song_top) ui.song_top = focus;
    if (focus >= ui.song_top + rows) ui.song_top = focus - rows + 1;
    int total = 0;
    for (int i = 0; i < s->song_len; ++i) total += s->song[i].bars;
    for (int r = 0; r < rows; ++r) {
        int i = ui.song_top + r, y = 19 + r * rh;
        if (i >= s->song_len) {
            if (i == 0) { vs_gfx_text_bold(4, y + 8, "EMPTY", INK, 3); vs_gfx_text(4, y + 40, "KEY 1 ADDS THIS PATTERN", INK, 1); }
            break;
        }
        const struct vs_song_step *e = &s->song[i];
        int cur = i == ui.song_cur, play = (unsigned)i == pe;
        uint8_t c = cur ? BG : INK;
        if (cur) vs_gfx_rect(0, y, VS_W, rh - 2, INK);
        char b[16], n[4];
        sint(n, i + 1, 2); vs_gfx_text_bold(4, y + 6, n, c, 2);
        if (i == ui.song_from) vs_gfx_rect(32, y + 6, 3, 16, c);                    /* PLAY starts here */
        scopy(b, "PAT ", sizeof b); sint(n, e->pattern + 1, 2); scat(b, n, sizeof b);
        vs_gfx_text_bold(44, y + 6, b, c, 2);
        scopy(b, "X", sizeof b); sint(n, e->bars, 1); scat(b, n, sizeof b);
        bold_right(VS_W - 4, y + 6, b, c, 2);
        if (play) vs_gfx_rect(44, y + 24, (int)(pb + 1) * (VS_W - 48) / e->bars, 2, c);   /* how far through */
        if (!cur) dotted(0, y + rh - 2, VS_W);
    }
    char b[32], n[8];
    int secs = total * 240 / (s->mparam[VS_M_TEMPO] ? s->mparam[VS_M_TEMPO] : 120);
    sint(n, s->song_len, 1); scopy(b, n, sizeof b); scat(b, s->song_len == 1 ? " ENTRY  " : " ENTRIES  ", sizeof b);
    sint(n, total, 1); scat(b, n, sizeof b); scat(b, " BARS  ", sizeof b);
    sint(n, secs / 60, 1); scat(b, n, sizeof b); scat(b, ":", sizeof b); sint(n, secs % 60, 2); scat(b, n, sizeof b);
    vs_gfx_text_bold(4, 204, b, INK, 1);
    bottom(now, "1 ADD 2 DEL 3 ON/OFF 4 START");
}

/* --- HOME: She Who Weeps --- */
static const char *home_line(uint32_t now)
{
    if ((int32_t)(ui.seam_until - now) > 0) return "YOU FOUND THE SEAM.";
    if (ui.knob_focus < 4 && ui.knob_at && now - ui.knob_at < 2500u)     /* the knob just turned, explained */
        return help_sound(ui.track, SOUND_P(ui.knob_focus));
    if (ui.possessed) return "DOWN. AND DOWN.";
    if (ui.perf & VS_PERF_DROWN) return "UNDER. ALL OF IT.";
    if (ui.perf & VS_PERF_ENTOMB) return "STAY. STAY.";
    if (ui.perf & VS_PERF_BLOOM) return "IT IS GROWING.";
    if (ui.saved_at && now - ui.saved_at < 4000u) return "IT WILL REMEMBER.";
    if (ui.loaded_at && now - ui.loaded_at < 4000u) return "IT REMEMBERS YOU.";
    if (vs_state()->current == 12) return "NOT THIS ONE.";
    if (vs_state()->mparam[VS_M_TEMPO] == 66) return "THE ROOM HAS CHANGED.";
    const char *talk = her_talk(now);
    return talk ? talk : her_lines[(now / 4500u * 7u) % (unsigned)N_LINES];
}

/* Her line, on one row. While flip < 260 the letters spin before they
 * settle, like a departures board. */
static void words(const char *say, int y, int flip)
{
    char ln[41]; int n = 0;
    for (; say[n] && n < 40; ++n)
        ln[n] = say[n] <= ' ' ? ' ' : flip < 260 && (int)(vs_gfx_rand() % 260u) > flip ? (char)('A' + vs_gfx_rand() % 26u) : say[n];
    ln[n] = 0;
    vs_gfx_text_center(VS_W / 2, y, ln, BG, 1);
}
static void oval(int cx, int cy, int rx, int ry, uint8_t c)
{
    for (int y = -ry; y <= ry; ++y) {
        int w = 0; while (w < rx && (w + 1) * (w + 1) * ry * ry + y * y * rx * rx <= rx * rx * ry * ry) ++w;
        vs_gfx_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}
/* almost nothing: two lids, a tear from each, a mouth. Her eyes open and look
 * aside while CUdGEL's character talks; her mouth moves while she answers. */
static void her_face(int cx, int hy, uint32_t now)
{
    const int hears = listening(now), open = ducked() || hears;
    const int talks = talk_turn(now) == TALK_HERS && now - ui.cue_at < 2200u;
    for (int e = -1; e <= 1; e += 2) {
        int ex = cx + e * 8;
        for (int i = -5; i <= 5; ++i) {
            vs_gfx_rect(ex + i, hy + 1 - i * i / 9, 1, 2, INK);
            if (open) vs_gfx_rect(ex + i, hy - 3 + i * i / 9, 1, 2, INK);
        }
        if (open) vs_gfx_rect(ex - 1 + (hears ? 2 : 0), hy - 2, 3, 3, INK);
        int fall = (int)((now / 40u + (e > 0 ? 17u : 0u)) % 30u);
        vs_gfx_rect(ex - 1, hy + 4, 2, fall < 22 ? fall : 22, INK);
    }
    if (ui.possessed) vs_gfx_rect(cx - 4, hy + 15, 9, 11, INK);
    else { const int gape = talks ? (int)(now / 110u * 5u % 7u) : 0; vs_gfx_rect(cx - 3, hy + 19 - gape / 2, 7, 2 + gape, INK); }
}
/* Her other faces, as CUdGEL's character has his */
static void other_face(int form, int cx, int hy, uint32_t now)
{
    if (form == 0) {                                          /* the scream: lit from inside, all hollows */
        oval(cx, hy + 8, 34, 46, INK);
        for (int e = -1; e <= 1; e += 2) {
            oval(cx + e * 14, hy - 6, 9, 7, BG);
            vs_gfx_rect(cx + e * 14 - 1, hy, 3, 12 + (int)((now / 40u + (unsigned)(e + 1) * 9u) % 26u), BG);
        }
        oval(cx, hy + 31, 9, 15 + (int)(vs_gfx_rand() % 4u), BG);
    } else if (form == 1) {                                   /* the chorus: only her, three times */
        for (int e = -1; e <= 1; ++e) { oval(cx + e * 42, hy, 21, 31, INK); oval(cx + e * 42, hy, 19, 29, BG); her_face(cx + e * 42, hy, now); }
    } else if (form == 2) {                                   /* one eye, and it is looking */
        const int look = vs_gfx_isin((int)(now / 9u)) / 9, lid = (now / 90u) % 11u ? 27 : 3;
        oval(cx, hy + 6, 58, lid, INK);
        if (lid > 3) { oval(cx + look, hy + 6, 20, 20, BG); oval(cx + look, hy + 6, 9, ducked() ? 16 : 9, INK); }
    } else                                                    /* the well: no face, only down */
        for (int i = 0; i < 7; ++i) { const int q = 54 - i * 9 - (int)(now / 45u % 18u); if (q > 0) oval(cx, hy + 6, q, q * 7 / 8, i & 1 ? BG : INK); }
}

/* Her veil: thirty-one lines falling from her head and swaying, round a face
 * that is almost nothing. The kick pushes her under and opens her eyes; the
 * tail in the TANK makes the veil move. */
static int weeper(int cx, int y0, int y1, uint32_t now)   /* returns where her face is */
{
    int sink = (int)vs_duck_view(), tide = 40 + (int)vs_tank_view(), hy = y0 + 38 + sink / 20;
    for (int l = -15; l <= 15; ++l) {
        int a = l < 0 ? -l : l, py = hy - 30 + a * a / 9;
        for (int y = py; y < y1; ++y) {
            int d = y - py, spread = l * (d < 40 ? d / 12 : 3 + (d - 40) / 10) / 3;
            int sway = d > 50 ? vs_gfx_isin(d * 2 - (int)(now / 11u) + l * 9) * (d - 50) / 1500 * tide / 128 : 0;
            if (a < 12 || y > hy - 20) vs_gfx_hline(cx + l * 3 + spread + sway, y, a > 11 ? 1 : 2, INK);
        }
    }
    if (y1 == VS_H)                                           /* at boot, one fold is an iklwa: long blade, thin neck, shaft */
        for (int b = 0; b < 84; ++b) {
            const int d = b + 64, w = b < 50 ? (b < 32 ? b / 7 : (53 - b) / 5) : b > 55;
            const int x = cx + 1 + vs_gfx_isin(d * 2 - (int)(now / 11u)) * (d - 50) / 1500 * tide / 128;
            vs_gfx_hline(x - w - 2, y0 + 8 + d, w * 2 + 5, BG);
            vs_gfx_hline(x - w, y0 + 8 + d, w * 2 + 1, INK);
        }
    if (vs_state()->current != 12) { oval(cx, hy, 19, 29, BG); her_face(cx, hy, now); }   /* pattern 13: turned away */
    return hy;
}
/* --- On HOME the moves take the screen (every other page names them in its
 * header, top()): a red bar with one word, and each its own
 * weather. BLOOM: rings spreading. ENTOMB: the lid, everything still. DROWN:
 * the screen fills. DESCENT: it all runs downward. --- */
static void perf_overlay(uint32_t now)
{
    static uint32_t since; static unsigned was; static int water;
    unsigned pf = vs_perf_now();
    if (pf & ~was) since = now;
    was = pf;
    if (pf & VS_PERF_DROWN) water += (170 - water) / 6; else water -= (water + 5) / 6;
    if (pf & VS_PERF_BLOOM)
        for (int r = 0; r < 7; ++r) {
            int rad = 10 + (int)((now / 14u + (unsigned)r * 22u) % 154u);
            for (int a = 0; a < 256; ++a) vs_gfx_rect(120 + vs_gfx_isin(a + 64) * rad / 127, 121 + vs_gfx_isin(a) * rad * 7 / 1270, 2 + rad / 60, 2, INK);
        }
    if (pf & VS_PERF_DESCENT) {
        int depth = (int)(now - since) / 25; if (depth > 34) depth = 34;
        for (int x = 0; x < VS_W; ++x) {
            int d = depth / 2 + (vs_gfx_isin(x * 5 + (int)(now / 20u)) * 9 + vs_gfx_isin(x * 17) * 6) * depth / 4300 + (int)(vs_gfx_rand() % 4u);
            if (d > 0) for (int y = 222; y > 18 + d; --y) vs_gfx_pixel(x, y, (uint8_t)vs_gfx_get(x, y - d));
        }
    }
    if (water > 2) {
        int lv = 224 - water;
        for (int x = 0; x < VS_W; ++x) {
            int ys = lv + vs_gfx_isin(x * 3 + (int)(now / 12u)) * 7 / 127 + vs_gfx_isin(x * 7 - (int)(now / 7u)) * 4 / 127;
            for (int y = ys < 17 ? 17 : ys; y < 224; ++y) if (y < ys + 3 || (y - ys) / 5 + 3 > bay(x, y)) vs_gfx_pixel(x, y, INK);
        }
    }
    if (!pf) return;
    const char *word = pf & VS_PERF_DESCENT ? "DESCENT" : pf & VS_PERF_DROWN ? "DROWN" : pf & VS_PERF_ENTOMB ? "ENTOMB" : "BLOOM";
    int y = 98 + (pf & VS_PERF_DESCENT ? vs_gfx_isin((int)(now / 6u)) * 3 / 127 : 0), tw = vs_gfx_text_bold_width(word, 4);
    vs_gfx_rect(0, y, VS_W, 46, INK);
    vs_gfx_rect(0, y + 2, VS_W, 1, BG); vs_gfx_rect(0, y + 43, VS_W, 1, BG);
    vs_gfx_text_bold((VS_W - tw) / 2, y + 7, word, BG, 4);
}

/* The tracks' filters side by side, the selected one solid. The curve is what
 * the knobs say; the upright line is where the cutoff is this moment. */
static void home_filters(void)
{
    for (int t = 0; t < VS_TRACKS; ++t) {
        const uint8_t *p = vs_state()->param[t];
        const int x0 = t * 81, sel = t == ui.track; const uint8_t c = sel ? BG : INK;
        int8_t o[64]; filter_pts(t, p[VS_CUT] / 2, p[VS_RES], p[VS_DUCKCUT], o);
        if (sel) vs_gfx_rect(x0, 163, 78, 44, INK); else vs_gfx_frame(x0, 163, 78, 44, INK);
        const int at = vs_track_activity((unsigned)t) > 2 ? 2 + (int)vs_cut_now((unsigned)t) * 73 / 127 : -9;
        for (int x = 2, ly = 0; x < 76; ++x) {
            const int y = 180 - o[(x - 2) * 63 / 73] * 14 / 100, d = x == 2 ? 0 : ly - y;
            vs_gfx_rect(x0 + x, d < 0 ? ly : y, 1, (d < 0 ? -d : d) + 2, c);
            for (int q = y + 3; q < 196; ++q) if ((x >= at && x < at + 2) || bay(x, q) < 4) vs_gfx_pixel(x0 + x, q, c);
            ly = y;
        }
        vs_gfx_text_center(x0 + 39, 198, vs_track_name((unsigned)t), c, 1);
    }
}

enum { FLOOR = 148 };                                        /* on HOME she has the screen down to here */
static void home_knobs(uint32_t now);
static void draw_home(uint32_t now)
{
    const uint8_t *mp = vs_state()->mparam;
    const int cx = VS_W / 2, hy = weeper(cx, 6, FLOOR, now);
    /* how hard the TANK is pushed, on its FX pages. It shows:
     * static in her face, the screen tearing, her other faces breaking through. */
    const int sink = mp[VS_M_SINK] - 64, over = mp[VS_M_REGEN] - 112, drive = mp[VS_M_NODE] < 32 ? 0 : mp[VS_M_TDRIVE] - 32;   /* 112: 100% */
    const int rage = (drive > 0 ? drive : 0) + (over > 0 ? over * 8 : 0) + 2 * (sink < 0 ? -sink : sink);
    int form = -1, edge = 0;
    if (vs_state()->current != 12) {
        for (int i = (int)vs_output_peak() / 6 + rage / 4; i > 0; --i) {
            const int x = (int)(vs_gfx_rand() % 37u) - 18, y = (int)(vs_gfx_rand() % 57u) - 28;
            if (x * x * 5 + y * y * 2 < 1600) vs_gfx_pixel(cx + x, hy + y, INK);
        }
        const uint32_t ph = now % 11000u;                    /* every 11 s one glitches in, holds, and glitches out */
        if (ph >= 9300u) {
            const int t = (int)(ph - 9300u);
            form = (int)((now / 11000u * 7u + 1u) % 4u);
            edge = t < 280 ? 280 - t : t > 1420 ? t - 1420 : 0;
            if (edge && (int)(vs_gfx_rand() % 280u) < edge) form = -1;
        }
        if (form < 0 && rage > 40 && (int)(vs_gfx_rand() % 900u) < rage - 40) { form = (int)(vs_gfx_rand() & 3u); edge = rage / 2; }
        if (ui.possessed) { form = 0; edge = vs_gfx_rand() & 3u ? 0 : 200; }   /* DESCENT: the scream holds */
        if (form >= 0) other_face(form, cx, hy, now);
    }
    if (rage > 24) glitch_rows(0, FLOOR, rage / 24, rage / 12);
    if (edge || (form >= 0 && (vs_gfx_rand() & 3u) == 0)) {  /* tearing: slices thrown wide, a few blocks flipped */
        glitch_rows(0, FLOOR, 4 + edge / 20, 10 + edge / 6);
        for (int k = 0; k < 1 + edge / 70; ++k) {
            const int bx = (int)(vs_gfx_rand() % 200u), by = (int)(vs_gfx_rand() % 136u), bw = 12 + (int)(vs_gfx_rand() % 28u), bh = 2 + (int)(vs_gfx_rand() % 10u);
            for (int y = by; y < by + bh; ++y) for (int x = bx; x < bx + bw; ++x) vs_gfx_pixel(x, y, !vs_gfx_get(x, y));
        }
    }
    vs_crt_state.shake = vs_duck_view() > 220u || rage > 300 ? (int)(vs_gfx_rand() % 3u) - 1 : 0;
    perf_overlay(now);                                       /* over her, never over the knobs */
    home_knobs(now);
}
static void home_knobs(uint32_t now)
{
    vs_gfx_rect(0, FLOOR, VS_W, VS_H - FLOOR, BG);
    vs_gfx_rect(0, FLOOR, VS_W, 13, INK);
    static const char *shown; static uint32_t shown_at;
    const char *say = home_line(now);
    if (say != shown) { shown = say; shown_at = now; }
    words(say, FLOOR + 3, now - shown_at < 260u ? (int)(now - shown_at) : 260);
    home_filters();
    /* the knobs: the track's FILTER page; the one turned last is inverted */
    for (int k = 0; k < 4; ++k) {
        const int x = k * 60, on = ui.knob_focus == k && now - ui.knob_at < 1500u; const uint8_t c = on ? BG : INK;
        char v[8], kn[3] = { 'K', (char)('1' + k), 0 };
        vs_param_format((unsigned)ui.track, (unsigned)(VS_CUT + k), v);
        if (on) vs_gfx_rect(x, 210, 59, 30, INK);
        vs_gfx_text(x + 3, 213, vs_param_label((unsigned)ui.track, (unsigned)(VS_CUT + k)), c, 1);
        vs_gfx_text(x + 3, 227, kn, c, 1);
        vs_gfx_text_bold(x + 19, 227, v, c, 1);
    }
}

/* --- Boot: she stands there, the name comes up through her, then both sink.
 * Then the words scroll up out of the dark and stay until BOOT_MS. --- */
static void draw_boot(uint32_t now)
{
    uint32_t t = now - ui.boot_start;
    vs_gfx_clear(BG);
    if (t > 6000u) {
        int y = VS_H - (int)(t - 6000u) / 18;
        if (y < 34) y = 34;
        for (const char *p = "YOUR WELL,\0MAGIC MAKER,\0RUNS DEEP AND DARK.\0LOWER ME DOWN TO\0SHE WHO WEEPS,\0LAY ME STILL\0IN MY CRADLE.\0"; *p; p += slen(p) + 1, y += 26)
            vs_gfx_text_center(VS_W / 2, y, p, INK, 2);
        return;
    }
    weeper(VS_W / 2, 2, VS_H, now);
    if (t > 700u) {
        int w = vs_gfx_text_bold_width("IKLwA", 5), rise = t < 1500u ? (int)(1500u - t) / 9 : 0;
        vs_gfx_rect(0, 150 + rise, VS_W, 50, INK);
        vs_gfx_text_bold((VS_W - w) / 2, 155 + rise, "IKLwA", BG, 5);
        vs_gfx_rect(0, 206 + rise, VS_W, VS_H, BG);
#ifdef VS_FW_VERSION
        vs_gfx_text_center(VS_W / 2, 212 + rise, "BY VoXTECH  v" VS_FW_VERSION, INK, 1);
#else
        vs_gfx_text_center(VS_W / 2, 212 + rise, "BY VoXTECH", INK, 1);
#endif
        if (t > 2200u) vs_gfx_text_center(VS_W / 2, 226, vs_linked() ? "CUdGEL IS HERE" : "LISTENING FOR CUdGEL", INK, 1);
    }
    if (t > 3600u) {                                         /* going under */
        int lv = VS_H - (int)(t - 3600u) / 10;
        for (int x = 0; x < VS_W; ++x) {
            int y = lv + vs_gfx_isin(x * 3 + (int)(t / 9u)) * 6 / 127;
            vs_gfx_rect(x, y, 1, VS_H * 2, BG); vs_gfx_rect(x, y, 1, 3, INK);
        }
    }
}

void vs_ui_draw(uint32_t now)
{
    ++ui.frame;
    if (ui.boot_start == 0xffffffffu) ui.boot_start = now;
    vs_crt_state.invert = (int32_t)(ui.seam_until - now) > 0 && ((now / 90u) % 3u) != 0;
    vs_crt_state.shake = 0;
    int run = vs_running();
    if (ui.was_running && !run) ui.stopped_at = now;
    if (!ui.stopped_at) ui.stopped_at = now;
    ui.was_running = run;
    if (run) ui.ever_played = 1;
    hits_update(now);
    if (vs_link_cue_now() != ui.cue) { ui.cue = vs_link_cue_now(); ui.cue_at = now; }
    if (ui.view == VIEW_BOOT) { draw_boot(now); return; }
    /* a knob turning on HOME: every other frame is the shapes and knobs alone, so they follow the hand */
    if (ui.view == VIEW_HOME && (ui.frame & 1u) && now - ui.knob_at < 400u) { home_knobs(now); return; }
    vs_gfx_clear(BG);
    switch (ui.view) {
    case VIEW_SEQ: draw_seq(now); break;
    case VIEW_SOUND: draw_sound(now); break;
    case VIEW_FX: draw_fx(now); break;
    case VIEW_FILE: draw_files(now); break;
    case VIEW_CORRUPT: draw_corrupt(now); break;
    case VIEW_MIX: draw_mixer(now); break;
    case VIEW_LFO: draw_lfo(now); break;
    case VIEW_SONG: draw_song(now); break;
    case VIEW_HOME: draw_home(now); break;
    case VIEW_KEY: draw_key(now); break;
    case VIEW_LINK: draw_link(now); break;
    case VIEW_PUNCH: draw_punch(now); break;
    case VIEW_BEND: draw_bend(now); break;
    default: draw_glo(now); break;
    }
}
