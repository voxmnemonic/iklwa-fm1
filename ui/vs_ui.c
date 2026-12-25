/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * IKLwA: panel logic, with CUdGEL's buttons and gestures.
 * Look: its negative, red type on black (drawn in vs_draw.h). */
#include "vs_ui.h"
#include "vs_gfx.h"
#include "../engine/vs_engine.h"

enum { VIEW_BOOT, VIEW_SEQ, VIEW_SOUND, VIEW_FX, VIEW_GLO, VIEW_FILE, VIEW_HOME, VIEW_CORRUPT, VIEW_MIX, VIEW_LFO, VIEW_SONG, VIEW_KEY, VIEW_PUNCH, VIEW_LINK, VIEW_BEND };

static const uint8_t white_keys[16] = { 0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26 };
static const uint8_t black_keys[11] = { 1,3,5,8,10,13,15,17,20,22,25 };
#define N_SOUND 9
#define BOOT_MS 14000u                            /* the boot screen, then the words */
#define N_FX 5
static const char *const fx_pages[N_FX] = { "CHORUS", "TANK", "NODE", "DUCK", "OUTPUT" };

/* She Who Weeps's lines: all original. Up to three lines of 23 characters. */
static const char *const her_lines[] = {
    "THE WATER REMEMBERS\nEVERY NOTE.",
    "SHE WAS SINGING\nBEFORE YOU CAME IN.",
    "NOTHING ENDS.\nIT ONLY GETS DARKER.",
    "LET IT RING.\nLET IT RING DOWN.",
    "THE KICK KNOCKS.\nSHE OPENS HER EYES.",
    "EVERY TAIL IS A\nROOM YOU LEFT.",
    "HOLD THE NOTE UNTIL\nIT HOLDS YOU.",
    "THE FLOOR IS\nFURTHER THAN IT WAS.",
    "PAST ONE HUNDRED\nIT FEEDS ITSELF.",
    "GRIEF IS A\nLOW FREQUENCY.",
    "SOMETHING STILL MOVES\nUNDER THE LID.",
    "THE CHORUS IS ONLY\nHER, THREE TIMES.",
    "SINK A LITTLE.\nTHEN A LITTLE MORE.",
    "SILENCE IS JUST\nA LONGER REVERB.",
    "HER BROTHER HITS.\nSHE ANSWERS.",
    "THE VEIL MOVES WHEN\nNO ONE PLAYS.",
};
#define N_LINES ((int)(sizeof her_lines / sizeof her_lines[0]))
/* Her half of the talk with CUdGEL's Magic Maker. Line k belongs with line k
 * of his talk_lines, in CUdGEL's ui/vs_ui.c: change them together. He opens
 * the even ones, she opens the odd ones. At most 38 characters. */
static const char *const talk_lines[] = {
    "BROTHER. YOU ARE STILL LOUD.",
    "I CAN HEAR YOU THROUGH THE WATER.",
    "NO ONE TAUGHT ME TO LET GO.",
    "WHY DO YOU HIT SO HARD?",
    "I WAS UNDER FOR ALL OF IT.",
    "SOMETHING IS DOWN HERE WITH ME.",
    "YOURS HAS TEETH.",
    "DO YOU EVER SLEEP, BROTHER?",
    "I ALWAYS DO. YOU NEVER SAY SORRY.",
    "YOUR SNARE HAS A SECOND SHADOW.",
    "YOU STILL HAVE THE LAST ONE.",
    "THEY ARE LISTENING TO US.",
    "THE ONE WHO JOINED US. BE GENTLE.",
    "WHAT IS AT THE END OF THE LOOP?",
    "BREAK IT, AND I WILL RING.",
    "IF THE CABLE COMES OUT, KEEP TIME.",
};
#define N_TALK (sizeof talk_lines / sizeof talk_lines[0])

static struct {
    int view, sound_page, fx_page, step_page, track, live;
    uint32_t prev_keys, prev_buttons;
    char notice[32]; uint32_t notice_until;
    uint32_t boot_start, frame;
    struct vs_ui_hooks hooks;
    /* home-screen flavor */
    const char *line; uint32_t line_at; int line_next;
    uint32_t saved_at, loaded_at, stopped_at, seam_until;
    unsigned perf; int was_running, ever_played;
    /* FILES page */
    int file_cur, name_pos;
    int confirm_key; uint32_t confirm_until;           /* armed double-press action */
    char slot_name[VS_SLOTS][13]; uint8_t slot_used[VS_SLOTS], slots_known;
    /* its other three lists: each track's sounds */
    uint8_t bank, snd_at[VS_PATTERNS][VS_TRACKS];       /* 0 projects, 1-3 a track; the slot + 1 each track's sound came from */
    char snd_name[VS_NAME_LEN];
    struct vs_sound was; uint8_t was_pat;               /* the track as it was when its list opened or this pattern came in, for BACK */
    /* SCL / ARP: a tap opens CORRUPT / MIXER, held with a step key they edit */
    uint32_t scl_at, arp_at; uint8_t scl_used, arp_used;
    uint32_t edit_at; uint8_t edit_used, keys;          /* a tap of EDIT = KEYS mode */
    /* CORRUPT (the SCL page). One undo: the track as it was before
     * the last key's mutation; that key again restores it. */
    uint8_t cr_amount, cr_mode, cr_track; int8_t cr_key;
    uint8_t cr_undo[VS_MAX_STEPS], cr_ext[VS_MAX_STEPS]; uint32_t cr_at, cr_rng;
    /* a held step key: K1-K4 set its note; released untouched, an on step turns off */
    int hold_key, hold_step, hold_track; uint8_t hold_was_on, hold_edit;
    /* LFO: a tap opens the track's LFOs (again: the other one); held on its own, DESCENT */
    uint32_t lfo_at; uint8_t lfo_used, possessed, lfo_page;
    uint16_t bat16;                                     /* battery ADC x16, smoothed (0: no reading) */
    uint8_t solo, solo_mute;                          /* ARP + black key: soloed tracks; the mutes from before */
    uint32_t enc_at[7];                               /* when each encoder last moved: fast turns go further */
    int song_cur, song_top; uint8_t song_from;        /* SONG page: cursor, scroll, start entry */
    uint8_t knob_focus;                               /* the last of K1-K4 turned */
    uint32_t knob_at;                                 /* when a knob last turned */
    uint8_t mix_cur;                                  /* MIXER: 0-2 the tracks, then CHOR, TANK, MAIN */
    uint32_t oct_at; uint8_t oct; int8_t brush;       /* OCT: 1 down, 2 bending; BEND page: the level the keys paint */
    uint8_t punch_row;                                /* PUNCH page: the row the steps paint */
    unsigned cue; uint32_t cue_at;                    /* CUdGEL's last cue (vs_link_cue_now), and when it came */
} ui;

/* ------------------------------------------------------------------ */
static void scopy(char *d, const char *s, int max) { int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; ++i; } d[i] = 0; }
static int slen(const char *s) { int n = 0; while (s[n]) ++n; return n; }
static void sint(char *o, int v, int width)
{
    char t[12]; int n = 0; unsigned u = (unsigned)(v < 0 ? -v : v);
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n < width) t[n++] = '0';
    int k = 0; if (v < 0) o[k++] = '-';
    while (n) o[k++] = t[--n];
    o[k] = 0;
}
static void scat(char *d, const char *s, int max) { int n = slen(d); scopy(d + n, s, max - n); }

void vs_ui_notice(const char *text, uint32_t now, uint32_t ms)
{
    scopy(ui.notice, text, sizeof ui.notice);
    ui.notice_until = now + ms;
}

void vs_ui_init(const struct vs_ui_hooks *hooks)
{
    ui.confirm_key = -1; ui.hold_key = -1;
    ui.view = VIEW_BOOT;
    ui.track = 0;
    if (hooks) ui.hooks = *hooks;
    ui.boot_start = 0xffffffffu;
    ui.brush = 3; ui.cr_amount = 4; ui.cr_key = -1;
}

static struct vs_pattern *pat(void) { struct vs_state *s = vs_state(); return &s->pattern[s->current]; }
static int track_len(int t) { int l = pat()->length[t]; return l ? l : 16; }

/* Stepped parameters move one option per detent. */
static int param_step(int p)
{
    switch (p) {
    case VS_DTYPE: return 22;
    case VS_WAVE: if (ui.track) return ui.track == VS_LEAD_T ? 13 : 16; return 22;
    case VS_RATIO: if (ui.track) return ui.track == VS_LEAD_T ? 26 : 8; return 22;
    case VS_X1: return ui.track ? 1 : 22;
    case VS_DUCKCUT: return ui.track == VS_LEAD_T ? 26 : 1;
    default: return 1;
    }
}
static int mparam_step(int p)
{
    switch (p) {
    case VS_M_NODE: return 32;
    case VS_M_DKFROM: return 12;
    case VS_M_DKREL: return 16;
    default: return 1;
    }
}
static int snap(int v, int step) { return step > 1 ? (v / step) * step + step / 2 : v; }

/* GLO page and SEQ-page knobs: TEMPO, SWING, LENGTH, PATTERN */
static void glo_edit(int k, int d, uint32_t now)
{
    struct vs_state *s = vs_state();
    char b[24];
    switch (k) {
    case 0: vs_mparam_set(VS_M_TEMPO, s->mparam[VS_M_TEMPO] + d); break;
    case 1: vs_mparam_set(VS_M_SWING, s->mparam[VS_M_SWING] + d); break;
    case 2: {
        int l = track_len(ui.track) + d; if (l < 1) l = 1; if (l > VS_MAX_STEPS) l = VS_MAX_STEPS;
        pat()->length[ui.track] = (uint8_t)l;
        break;
    }
    case 3: {
        int target = (vs_pattern_pending() != 0xff ? (int)vs_pattern_pending() : s->current) + (d > 0 ? 1 : -1);
        if (target < 0) target = 0;
        if (target >= VS_PATTERNS) target = VS_PATTERNS - 1;
        vs_pattern_select((unsigned)target);
        scopy(b, vs_running() ? "QUEUED PATTERN " : "PATTERN ", sizeof b);
        char n[4]; sint(n, target + 1, 2); scat(b, n, sizeof b);
        vs_ui_notice(b, now, 900);
        break;
    }
    }
}

static void bend_text(char *b, int t, int level, int bmax)      /* "+12 ST" */
{
    char n[6]; const int s = vs_bend_semis((unsigned)t, level);
    scopy(b, s > 0 ? "+" : "", bmax); sint(n, s, 1); scat(b, n, bmax); scat(b, " ST", bmax);
}
static void bend_notice(int t, int level, uint32_t now)
{
    char b[16], n[10]; scopy(b, "BEND ", sizeof b); bend_text(n, t, level, sizeof n); scat(b, n, sizeof b);
    vs_ui_notice(b, now, 700);
}
static void step_press(int i, uint32_t held, uint32_t now)
{
    struct vs_pattern *p = pat();
    int t = ui.track, s = ui.step_page * 16 + i;
    if (held & (1u << VS_B_EDIT)) {           /* EDIT + key: clear the step's locks */
        unsigned n = vs_lock_clear(vs_state()->current, (unsigned)s, (unsigned)t);
        vs_ui_notice(n ? "LOCKS CLEARED" : "NO LOCKS ON STEP", now, 900);
        return;
    }
    if (held & (1u << VS_B_HOME)) {           /* HOME + key: pattern */
        vs_pattern_select((unsigned)i);
        char b[24]; scopy(b, vs_running() ? "QUEUED PATTERN " : "PATTERN ", sizeof b);
        char n[4]; sint(n, i + 1, 2); scat(b, n, sizeof b);
        vs_ui_notice(b, now, 900);
        return;
    }
    if (held & (1u << VS_B_SCL)) {            /* SCL + key: length */
        ui.scl_used = 1;
        p->length[t] = (uint8_t)(s + 1);
        char b[24]; scopy(b, "LENGTH ", sizeof b); char n[4]; sint(n, s + 1, 1); scat(b, n, sizeof b);
        vs_ui_notice(b, now, 900);
        return;
    }
    if (s >= track_len(t)) { vs_ui_notice("PAST TRACK LENGTH", now, 900); return; }
    uint8_t v = p->steps[t][s];
    if (held & (1u << VS_B_LFO)) {            /* LFO + key: accent */
        ui.lfo_used = 1;
        v = (uint8_t)((v & VS_STEP_ACCENT) ? (v & ~VS_STEP_ACCENT) : (v | VS_STEP_ACCENT | VS_STEP_ON));
    } else if (held & (1u << VS_B_ARP)) {     /* ARP + key: ratchet 1..4 */
        ui.arp_used = 1;
        unsigned r = ((v >> 2) & 3u) + 1u; if (!(v & VS_STEP_ON)) r = 0;
        v = (uint8_t)((v & ~VS_STEP_RATCHET) | VS_STEP_ON | ((r & 3u) << 2));
        char b[16]; scopy(b, "RATCHET X", sizeof b); char n[3]; sint(n, (int)(r & 3u) + 1, 1); scat(b, n, sizeof b);
        vs_ui_notice(b, now, 700);
    } else if (ui.hold_key >= 0 && ui.hold_track == t && ui.hold_step != s) {
        /* a step held, another tapped: paste the held one there, locks and all */
        struct vs_state *st = vs_state();
        int from = ui.hold_step, full = 0;
        ui.hold_edit = 1;                     /* the held step stays as it is on release */
        v = p->steps[t][from]; p->ext[t][s] = p->ext[t][from];
        vs_lock_clear(st->current, (unsigned)s, (unsigned)t);
        for (int k = 0; k < VS_LOCKS; ++k) {
            const struct vs_lock l = st->lock[st->current][k];
            if (l.step == from && l.track == t && vs_lock_set(st->current, (unsigned)s, (unsigned)t, l.param, l.value) < 0) full = 1;
        }
        char b[28], n[4]; scopy(b, "STEP ", sizeof b); sint(n, from + 1, 1); scat(b, n, sizeof b);
        scat(b, " PASTED TO ", sizeof b); sint(n, s + 1, 1); scat(b, n, sizeof b);
        vs_ui_notice(full ? "PASTED: LOCKS FULL (16)" : b, now, 900);
    } else {                                  /* plain: on now; off on release unless a note was set */
        ui.hold_key = i; ui.hold_step = s; ui.hold_track = t;
        ui.hold_was_on = (uint8_t)(v & VS_STEP_ON); ui.hold_edit = 0;
        if (!(v & (VS_STEP_ON | VS_STEP_NOTE)) && !p->ext[t][s] && t == VS_DRONE_T) p->ext[t][s] = VS_LEN_HOLD;   /* drones hold until the next */
        v = (uint8_t)(v | VS_STEP_ON);
    }
    p->steps[t][s] = v;
}

/* ---------------- DESCENT (LFO held alone) ---------------- */
static void possess(int on) { ui.possessed = (uint8_t)on; }

/* ---------------- SONG page ---------------- */
static void song_action(int key, uint32_t now)
{
    struct vs_state *s = vs_state();
    int c = ui.song_cur;
    if (key == 0) {                                   /* ADD: a copy of this entry after it */
        if (s->song_len >= VS_SONG_LEN) { vs_ui_notice("SONG FULL (64)", now, 1000); return; }
        struct vs_song_step e;
        if (s->song_len) e = s->song[c];
        else {                                         /* the first: this pattern, its longest track */
            int bars = 1;
            for (int t = 0; t < VS_TRACKS; ++t) { int b = (track_len(t) + 15) / 16; if (b > bars) bars = b; }
            e.pattern = s->current; e.bars = (uint8_t)bars;
        }
        int at = s->song_len ? c + 1 : 0;
        for (int i = s->song_len; i > at; --i) s->song[i] = s->song[i - 1];
        s->song[at] = e; ++s->song_len; ui.song_cur = at;
        vs_ui_notice("ADDED", now, 700);
    } else if (key == 1) {                            /* DELETE this entry */
        if (!s->song_len) return;
        for (int i = c; i + 1 < s->song_len; ++i) s->song[i] = s->song[i + 1];
        --s->song_len;
        if (ui.song_cur >= s->song_len && ui.song_cur) --ui.song_cur;
        vs_ui_notice("REMOVED", now, 700);
    } else if (key == 2) {                            /* SONG MODE on / off */
        s->song_on = !s->song_on;
        vs_ui_notice(s->song_on ? "SONG MODE ON" : "SONG MODE OFF", now, 1000);
    } else {                                          /* PLAY starts here */
        ui.song_from = (uint8_t)c; vs_song_from((unsigned)c);
        char b[24], n[4]; scopy(b, "PLAY STARTS AT ", sizeof b); sint(n, c + 1, 2); scat(b, n, sizeof b);
        vs_ui_notice(b, now, 1000);
    }
}

/* ---------------- FILES page ---------------- */
static const char name_chars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-#";

/* The stock projects sit in the last slots, each until one is saved over it */
#define STOCK_AT (VS_SLOTS - VS_STOCKS)
/* One of the open list's sounds: 1 saved, 2 built in, 0 empty */
static int sound_read(unsigned i, struct vs_sound *s)
{
    const unsigned t = ui.bank - 1u;
    if (ui.hooks.sound && ui.hooks.sound(t * VS_SLOTS + i, s, VS_SND_READ) == 0) return 1;
    return vs_sound_builtin(t, i, s) ? 2 : 0;
}
static void name_copy(char *d, const char *s) { for (int i = 0; i < VS_NAME_LEN; ++i) d[i] = s[i]; }
static void files_refresh(void)
{
    for (unsigned i = 0; i < VS_SLOTS; ++i) {
        struct vs_sound s; const char *from = 0; char *nm = ui.slot_name[i]; int n = VS_NAME_LEN, used = 0;
        if (ui.bank) { used = sound_read(i, &s); if (used) from = s.name; }
        else if (ui.hooks.slot_info && ui.hooks.slot_info(i, nm) == 1) { ui.slot_used[i] = 1; continue; }
        else if (i >= STOCK_AT) { used = 2; from = vs_stock_name(i - STOCK_AT); }
        if (from) name_copy(nm, from); else n = 0;
        while (n && nm[n - 1] == ' ') --n;
        nm[n] = 0;
        ui.slot_used[i] = (uint8_t)used;
    }
    ui.slots_known = 1;
}

#define SND_AT(t) ui.snd_at[vs_pattern_live()][t]
static void sound_keep(void) { ui.was_pat = (uint8_t)vs_pattern_live(); vs_sound_get(ui.bank - 1u, &ui.was); }
/* Open a list: 0 the projects, 1-3 a track's sounds */
static void file_bank(int b)
{
    ui.bank = (uint8_t)b; ui.confirm_key = -1; ui.name_pos = 0;
    ui.file_cur = vs_state()->slot < VS_SLOTS ? vs_state()->slot : 0;
    if (b) {
        const int t = b - 1, at = SND_AT(t);
        ui.track = t; ui.file_cur = at ? at - 1 : 0;
        const char *n = vs_track_name((unsigned)t);
        for (int i = 0; i < VS_NAME_LEN; ++i) ui.snd_name[i] = *n ? *n++ : ' ';
        struct vs_sound s;
        if (at && sound_read((unsigned)at - 1u, &s)) name_copy(ui.snd_name, s.name);
        sound_keep();
    }
    files_refresh();
}
static char *file_name(void) { return ui.bank ? ui.snd_name : vs_state()->name; }

static void name_char(int d)
{
    char *nm = file_name();
    int n = (int)sizeof name_chars - 1, k = 0;
    while (k < n && name_chars[k] != nm[ui.name_pos]) ++k;
    if (k >= n) k = 0;
    k = (k + d + n) % n;
    nm[ui.name_pos] = name_chars[k];
}

static void slot_label(char *b, int slot, int bmax)
{
    char n[4]; sint(n, slot + 1, 2);
    scopy(b, "SLOT ", bmax); scat(b, n, bmax);
}

/* Double-press confirm: returns 1 when this press completes an armed action. */
static int confirmed(int key, uint32_t now, const char *ask)
{
    if (ui.confirm_key == key && (int32_t)(ui.confirm_until - now) > 0) { ui.confirm_key = -1; return 1; }
    ui.confirm_key = key; ui.confirm_until = now + 2500u;
    vs_ui_notice(ask, now, 2500);
    return 0;
}

/* Another project is in: what the panel knew about the last one is gone */
static void fresh_project(void)
{
    for (int i = 0; i < VS_PATTERNS * VS_TRACKS; ++i) (&ui.snd_at[0][0])[i] = 0;
    ui.solo = 0; ui.cr_key = -1; ui.song_cur = ui.song_top = 0;
}

/* 0 LOAD, 1 SAVE, 2 CLEAR, 3 NEW; in a track's sounds 3 is BACK */
static void file_action(int act, uint32_t now)
{
    struct vs_state *s = vs_state();
    int slot = ui.file_cur;
    char b[32];
    possess(0);
    if (ui.bank) {
        const unsigned t = ui.bank - 1u, n = t * VS_SLOTS + (unsigned)slot;
        const int used = ui.slot_used[slot];
        uint8_t *at = &SND_AT(t);
        struct vs_sound snd;
        int r = 0;
        slot_label(b, slot, sizeof b);
        if (act == 0) {
            if (!sound_read((unsigned)slot, &snd)) { vs_ui_notice("EMPTY SLOT", now, 1000); return; }
            vs_sound_set(t, &snd); name_copy(ui.snd_name, snd.name); *at = (uint8_t)(slot + 1);
            scopy(b, "LOADED ", sizeof b); scat(b, ui.slot_name[slot], sizeof b);
        } else if (act == 1) {
            if (used && (used == 2 || *at != slot + 1) && !confirmed(1, now, "SLOT USED: SAVE AGAIN")) return;
            vs_sound_get(t, &snd); name_copy(snd.name, ui.snd_name);
            r = ui.hooks.sound ? ui.hooks.sound(n, &snd, VS_SND_WRITE) : -1;
            if (r == 0) { *at = (uint8_t)(slot + 1); ui.saved_at = now; scat(b, " SAVED", sizeof b); }
            else scopy(b, "SAVE FAILED", sizeof b);
        } else if (act == 2) {
            if (used != 1) { vs_ui_notice(used ? "BUILT IN: IT STAYS" : "ALREADY EMPTY", now, 1000); return; }
            if (!confirmed(2, now, "CLEAR SLOT: PRESS AGAIN")) return;
            r = ui.hooks.sound(n, &snd, VS_SND_ERASE);
            if (*at == slot + 1) *at = 0;
            scat(b, r == 0 ? " CLEARED" : " CLEAR FAILED", sizeof b);
        } else { vs_sound_set(t, &ui.was); *at = 0; scopy(b, "BACK AS IT WAS", sizeof b); }
        if (act == 0 || act == 3) { if (!vs_running()) vs_trigger(t, 100); }   /* hear it */
        vs_ui_notice(b, now, 1400);
        files_refresh();
        return;
    }
    if (act == 0) {
        if (!ui.slot_used[slot]) { vs_ui_notice("EMPTY SLOT", now, 1000); return; }
        int r = -1;
        if (ui.slot_used[slot] == 2) {
            vs_engine_load_stock((unsigned)slot - STOCK_AT); s->slot = (uint8_t)slot; vs_engine_apply_all();
            if (ui.hooks.save) r = ui.hooks.save();
        } else if (ui.hooks.slot_load) r = ui.hooks.slot_load((unsigned)slot);
        if (r == 0) { scopy(b, "LOADED ", sizeof b); scat(b, ui.slot_name[slot], sizeof b); ui.loaded_at = now; fresh_project(); }
        else scopy(b, "LOAD FAILED", sizeof b);
        vs_ui_notice(b, now, 1400);
    } else if (act == 1) {
        if (ui.slot_used[slot] && (ui.slot_used[slot] == 2 || s->slot != slot) && !confirmed(1, now, "SLOT USED: SAVE AGAIN")) return;
        int r = ui.hooks.slot_save ? ui.hooks.slot_save((unsigned)slot) : -1;
        if (r == 0) { slot_label(b, slot, sizeof b); scat(b, " SAVED", sizeof b); ui.saved_at = now; }
        else scopy(b, "SAVE FAILED", sizeof b);
        vs_ui_notice(b, now, 1400);
        files_refresh();
    } else if (act == 2) {
        if (ui.slot_used[slot] != 1) { vs_ui_notice(ui.slot_used[slot] ? "BUILT IN: IT STAYS" : "ALREADY EMPTY", now, 1000); return; }
        if (!confirmed(2, now, "CLEAR SLOT: PRESS AGAIN")) return;
        int r = ui.hooks.slot_erase ? ui.hooks.slot_erase((unsigned)slot) : -1;
        if (r == 0 && s->slot == slot) s->slot = 0xff;
        slot_label(b, slot, sizeof b); scat(b, r == 0 ? " CLEARED" : " CLEAR FAILED", sizeof b);
        vs_ui_notice(b, now, 1400);
        files_refresh();
    } else if (act == 3) {
        if (!confirmed(3, now, "NEW PROJECT: PRESS AGAIN")) return;
        vs_transport(0);
        vs_engine_new_project();
        vs_engine_apply_all();
        fresh_project();
        files_refresh();
        vs_ui_notice("NEW PROJECT: EMPTY", now, 1400);
    }
}

/* CORRUPT: key i mutates the track a little; the same key again undoes it */
static const char *const cr_modes[7] = { "ALL", "DRIFT", "SLIP", "STUTTER", "ERASE", "SPAWN", "ACCENT" };
static unsigned cr_rand(void) { uint32_t x = ui.cr_rng; x ^= x << 13; x ^= x >> 17; x ^= x << 5; ui.cr_rng = x; return x >> 8; }
static void corrupt(int key, uint32_t now)
{
    uint8_t *s = pat()->steps[ui.track], *x = pat()->ext[ui.track];
    int len = track_len(ui.track);
    char b[24], n[4];
    scopy(b, "KEY ", sizeof b); sint(n, key + 1, 1); scat(b, n, sizeof b);
    ui.cr_at = now;
    if (ui.cr_key == key && ui.cr_track == ui.track) {         /* again: as it was */
        for (int i = 0; i < VS_MAX_STEPS; ++i) { s[i] = ui.cr_undo[i]; x[i] = ui.cr_ext[i]; }
        ui.cr_key = -1;
        scat(b, ": RESTORED", sizeof b); vs_ui_notice(b, now, 1000);
        return;
    }
    for (int i = 0; i < VS_MAX_STEPS; ++i) { ui.cr_undo[i] = s[i]; ui.cr_ext[i] = x[i]; }
    ui.cr_key = (int8_t)key; ui.cr_track = (uint8_t)ui.track;
    ui.cr_rng = 0x9e3779b9u * (uint32_t)(key + 1) ^ (now | 1u);
    for (int c = 0; c < ui.cr_amount; ++c) {
        int i = (int)(cr_rand() % (unsigned)len), m = ui.cr_mode ? ui.cr_mode : 1 + (int)(cr_rand() % 6u);
        for (int k = 0; k < len && !(s[i] & VS_STEP_ON) == (m != 5); ++k) i = (i + 1) % len;   /* a hit (SPAWN: a gap) */
        uint8_t v = s[i];
        if (m == 1) {                                          /* DRIFT: a hit moves a step */
            int j = (i + (cr_rand() & 1u ? 1 : len - 1)) % len;
            if ((v & VS_STEP_ON) && !(s[j] & VS_STEP_ON)) { s[j] = v; s[i] = 0; x[j] = x[i]; }
        } else if (m == 2 && (v & VS_STEP_ON)) {               /* SLIP: its note moves */
            int nt = (v >> 4) + (cr_rand() & 1u ? 1 : -1) * (1 + (int)(cr_rand() & 1u));
            nt = nt < 0 ? 0 : (nt > 15 ? 15 : nt);
            s[i] = (uint8_t)((v & 0x0fu) | (unsigned)nt << 4);
        } else if (m == 3 && (v & VS_STEP_ON)) {               /* STUTTER: 1-3 extra hits */
            s[i] = (uint8_t)((v & ~VS_STEP_RATCHET) | (cr_rand() % 3u) << 2);
        } else if (m == 4 && (v & VS_STEP_ON)) s[i] = 0;       /* ERASE */
        else if (m == 5 && !(v & VS_STEP_ON)) {                /* SPAWN: a hit, its neighbour's note */
            s[i] = (uint8_t)(VS_STEP_ON | (s[(i + len - 1) % len] & VS_STEP_NOTE));
        } else if (m == 6 && (v & VS_STEP_ON)) s[i] = v ^ VS_STEP_ACCENT;
    }
    scat(b, ": CORRUPTED", sizeof b); vs_ui_notice(b, now, 900);
}

/* A knob turned fast goes further: up to 4 values a detent. */
static int accel(int k, int d, uint32_t now)
{
    uint32_t dt = now - ui.enc_at[k];
    ui.enc_at[k] = now;
    int a = d < 0 ? -d : d, m = dt < 45u ? 4 : (dt < 100u ? 2 : 1);
    if (a >= 3 && m < 3) m = 3;                  /* several detents in one read: a quick spin */
    return d * m;
}

/* the next (d = 1) or previous category; no row is lit until a knob turns */
static void cat_step(int *page, int pages, int d)
{
    *page = (*page + d + pages) % pages; ui.knob_focus = 4;
}
/* the parameter a sound-page entry edits; HOME has the FILTER page's */
#define SOUND_P(k) ((ui.view == VIEW_HOME ? VS_CUT : ui.sound_page * 4) + (k))
#define PARAM_NAME(t, p) vs_param_label((unsigned)(t), (unsigned)(p))

/* the grid's knobs: DRIVE, CUTOFF, DECAY (the DRONE: RELEASE), TUNE */
static int quick_p(int t, int k)
{
    static const uint8_t q[4] = { VS_DRIVE, VS_CUT, VS_DECAY, VS_TUNE };
    return k == 2 && t == VS_DRONE_T ? VS_REL : q[k];
}
void vs_ui_update(const struct vs_input *in, uint32_t now)
{
    struct vs_state *st = vs_state();
    if (ui.boot_start == 0xffffffffu) ui.boot_start = now;
    uint32_t held = in->buttons, press = in->buttons & ~ui.prev_buttons;
    if (in->battery) {                                  /* the battery: smoothed hard, it is a noisy divider */
        int b = in->battery * 16;
        ui.bat16 = (uint16_t)(ui.bat16 ? ui.bat16 + (b - ui.bat16) / 32 : b);
    }
    uint32_t kpress = in->keys & ~ui.prev_keys;
    uint32_t release = ui.prev_buttons & ~in->buttons;
    ui.prev_buttons = in->buttons; ui.prev_keys = in->keys;

    if (ui.view == VIEW_BOOT) {
        if (now - ui.boot_start > BOOT_MS || press || kpress) ui.view = VIEW_SEQ;   /* any key clears it, and does nothing else */
        vs_locks_prepare(); vs_lfo_tick(now);     /* a drum machine may have started us already */
        return;
    }

    /* OCT- / OCT+ held bends the track for as long as it is down; a tap, taken
     * on release, does what OCT does on that page. With a step held, a tap
     * bends the step. EDIT + OCT is something else. */
    {   const uint32_t oct = 1u << VS_B_OCT_DOWN | 1u << VS_B_OCT_UP, tap = release & oct;
        const int up = (press | (in->buttons & oct)) >> VS_B_OCT_UP & 1u;
        if ((press & oct) && !(held & (1u << VS_B_EDIT))) {
            if (ui.hold_key >= 0 && ui.hold_track != VS_DRONE_T) {
                uint8_t *e = &pat()->ext[ui.hold_track][ui.hold_step];
                int l = vs_bend_level(*e) + (up ? 1 : -1); l = l < -3 ? -3 : l > 3 ? 3 : l;
                *e = vs_bend_ext(*e, l); ui.hold_edit = 1; bend_notice(ui.hold_track, l, now);
            } else { ui.oct = 1; ui.oct_at = now; }
            press &= ~oct;
        }
        if (ui.oct == 1 && now - ui.oct_at >= 180u && (held & oct)) { ui.oct = 2; bend_notice(ui.track, up ? 3 : -3, now); }
        if (tap && !(held & oct)) { if (ui.oct == 1) press |= tap; ui.oct = 0; }
        const int dir = ui.oct != 2 ? 0 : up ? 1 : -1;
        vs_bend((unsigned)ui.track, dir);
        if (dir && ui.live && vs_running() && ui.track != VS_DRONE_T) {      /* REC: the steps going by keep it */
            uint8_t *e = &pat()->ext[ui.track][vs_track_position((unsigned)ui.track)];
            *e = vs_bend_ext(*e, dir * 3);
        }
    }
    /* --- buttons --- */
    if (press & (1u << VS_B_PLAY)) vs_transport(!vs_running());
    if (press & (1u << VS_B_REC)) {
        ui.live = !ui.live;
        vs_ui_notice(ui.live ? "LIVE: BLACK KEYS PLAY" : "LIVE OFF", now, 1100);
    }
    if (press & (1u << VS_B_SEQ)) {                   /* SEQ again: the punch-in lane, then the bends */
        ui.view = held & (1u << VS_B_EDIT) ? VIEW_SEQ : ui.view == VIEW_SEQ ? VIEW_PUNCH : ui.view == VIEW_PUNCH ? VIEW_BEND : VIEW_SEQ;
        ui.knob_focus = 4;
    }
    /* The sound and FX pages go a category at a time: ENV (or
     * FX) again or OCT+ = the next category, OCT- = the one before. */
    if (press & (1u << VS_B_ENV)) {
        if (ui.view == VIEW_SOUND) cat_step(&ui.sound_page, N_SOUND, 1);
        ui.view = VIEW_SOUND;
    }
    if (press & (1u << VS_B_FX)) {
        if (ui.view == VIEW_FX) cat_step(&ui.fx_page, N_FX, 1);
        ui.view = VIEW_FX;
    }
    if ((ui.view == VIEW_SOUND || ui.view == VIEW_FX) && !(held & (1u << VS_B_EDIT))) {
        int *pg = ui.view == VIEW_SOUND ? &ui.sound_page : &ui.fx_page, np = ui.view == VIEW_SOUND ? N_SOUND : N_FX;
        if (press & (1u << VS_B_OCT_UP)) cat_step(pg, np, 1);
        if (press & (1u << VS_B_OCT_DOWN)) cat_step(pg, np, -1);
        press &= ~((1u << VS_B_OCT_UP) | (1u << VS_B_OCT_DOWN));
    }
    /* A tap of EDIT on its own: the KEYS page (again: the grid). There the
     * white keys play the selected track in the key and scale, and record its
     * notes while REC and PLAY are on. Held with another control, EDIT does
     * what it always did. */
    if (press & (1u << VS_B_EDIT)) { ui.edit_at = now; ui.edit_used = 0; }
    if ((held & (1u << VS_B_EDIT)) && ((press & ~(1u << VS_B_EDIT)) || kpress)) ui.edit_used = 1;
    if ((release & (1u << VS_B_EDIT)) && !ui.edit_used && now - ui.edit_at < 500u) {
        /* off -> the KEYS page, keyboard on -> the grid, keyboard still on -> off */
        if (ui.view == VIEW_KEY) { ui.view = VIEW_SEQ; vs_ui_notice("KEYBOARD STAYS ON: EDIT = OFF", now, 1600); }
        else if (ui.keys) { ui.keys = 0; vs_ui_notice("KEYBOARD OFF: KEYS = STEPS", now, 1200); }
        else { ui.view = VIEW_KEY; ui.keys = 1; }
    }
    if (ui.view == VIEW_KEY && !(held & (1u << VS_B_EDIT))) {    /* OCT+/OCT-: the track an octave up/down */
        if (press & (1u << VS_B_OCT_UP)) vs_octave((unsigned)ui.track, 1);
        if (press & (1u << VS_B_OCT_DOWN)) vs_octave((unsigned)ui.track, -1);
        press &= ~((1u << VS_B_OCT_UP) | (1u << VS_B_OCT_DOWN));
    }
    if (ui.view == VIEW_FILE && !(held & (1u << VS_B_EDIT))) {   /* FILES: OCT or the PRESETS knob: projects, then each track's sounds */
        const int up = (press >> VS_B_OCT_UP & 1u) || in->enc[6] > 0, down = (press >> VS_B_OCT_DOWN & 1u) || in->enc[6] < 0;
        if (up || down) file_bank((ui.bank + (up ? 1 : VS_TRACKS)) % (VS_TRACKS + 1));
        press &= ~((1u << VS_B_OCT_UP) | (1u << VS_B_OCT_DOWN));
    }
    if (ui.view == VIEW_KEY) ui.keys = 1;
    if (ui.view == VIEW_LFO && !(held & (1u << VS_B_EDIT)) && (press & ((1u << VS_B_OCT_UP) | (1u << VS_B_OCT_DOWN)))) {
        ui.lfo_page ^= 1u; ui.knob_focus = 4;
        press &= ~((1u << VS_B_OCT_UP) | (1u << VS_B_OCT_DOWN));
    }
    /* EDIT + SEQ: clear the whole pattern, every track (press twice) */
    if ((press & (1u << VS_B_SEQ)) && (held & (1u << VS_B_EDIT)) && confirmed(10, now, "CLEAR PATTERN: AGAIN")) {
        for (int t = 0; t < VS_TRACKS; ++t) {
            for (int i = 0; i < VS_MAX_STEPS; ++i) pat()->steps[t][i] = pat()->ext[t][i] = 0;
            vs_lock_clear(st->current, 0xff, (unsigned)t);
        }
        for (int i = 0; i < 6; ++i) st->punch[st->current][i] = 0;
        vs_ui_notice("PATTERN CLEARED", now, 1200);
    }
    if (press & (1u << VS_B_GLO)) { ui.view = ui.view == VIEW_GLO ? VIEW_LINK : ui.view == VIEW_LINK ? VIEW_SONG : VIEW_GLO; ui.knob_focus = 4; }   /* again: LINK, then SONG */
    /* SCL / ARP: a quick tap on its own opens CORRUPT / MIXER (tap again: grid) */
    if (press & (1u << VS_B_SCL)) { ui.scl_at = now; ui.scl_used = 0; }
    if (press & (1u << VS_B_ARP)) { ui.arp_at = now; ui.arp_used = 0; }
    if ((release & (1u << VS_B_SCL)) && !ui.scl_used && now - ui.scl_at < 500u)
        ui.view = ui.view == VIEW_CORRUPT ? VIEW_SEQ : VIEW_CORRUPT;
    if ((release & (1u << VS_B_ARP)) && !ui.arp_used && now - ui.arp_at < 500u)
        ui.view = ui.view == VIEW_MIX ? VIEW_SEQ : VIEW_MIX;
    if (press & (1u << VS_B_HOME)) {                         /* HOME: her room, again: the grid */
        if (ui.view == VIEW_HOME) ui.view = VIEW_SEQ;
        else { ui.view = VIEW_HOME; ui.knob_focus = 4; ui.knob_at = 0; }
    }
    if (press & (1u << VS_B_OCT_DOWN)) {
        if (held & (1u << VS_B_EDIT)) {                     /* EDIT + OCT-: clear this track (press twice) */
            char b[24]; scopy(b, "CLEAR ", sizeof b); scat(b, vs_track_name((unsigned)ui.track), sizeof b); scat(b, ": OCT- AGAIN", sizeof b);
            if (confirmed(11, now, b)) {
                for (int s = 0; s < VS_MAX_STEPS; ++s) pat()->steps[ui.track][s] = pat()->ext[ui.track][s] = 0;
                vs_lock_clear(st->current, 0xff, (unsigned)ui.track);
                scopy(b, vs_track_name((unsigned)ui.track), sizeof b); scat(b, " CLEARED", sizeof b);
                vs_ui_notice(b, now, 1000);
            }
        } else if (ui.step_page > 0) --ui.step_page;
    }
    if (press & (1u << VS_B_OCT_UP)) {
        if (held & (1u << VS_B_EDIT)) {
            int next = (st->current + 1) % VS_PATTERNS;
            vs_pattern_copy((unsigned)next);
            for (int i = 0; i < VS_TRACKS; ++i) ui.snd_at[next][i] = SND_AT(i);
            char b[24]; scopy(b, "COPIED TO ", sizeof b); char n[4]; sint(n, next + 1, 2); scat(b, n, sizeof b);
            vs_ui_notice(b, now, 1100);
        } else if (ui.step_page < 3) ++ui.step_page;
    }
    /* LFO alone: after a moment, DESCENT for as long as it is held */
    if (press & (1u << VS_B_LFO)) { ui.lfo_at = now; ui.lfo_used = 0; }
    if (held & (1u << VS_B_LFO)) {
        if (!ui.lfo_used && !ui.possessed && now - ui.lfo_at >= 220u) possess(1);
    } else {
        if ((release & (1u << VS_B_LFO)) && !ui.lfo_used && !ui.possessed) {   /* a tap: LFOs, again: the other */
            if (ui.view == VIEW_LFO) ui.lfo_page ^= 1u, ui.knob_focus = 4;
            ui.view = VIEW_LFO;
        }
        possess(0);
    }
    if (ui.hold_key >= 0 && !(in->keys >> white_keys[ui.hold_key] & 1u)) {
        if (ui.hold_was_on && !ui.hold_edit) pat()->steps[ui.hold_track][ui.hold_step] &= VS_STEP_NOTE;
        ui.hold_key = -1;
    }
    if (press & (1u << VS_B_SAVE)) {
        possess(0);
        if (ui.view == VIEW_FILE) file_action(1, now);            /* SAVE again = save slot */
        else {
            ui.view = VIEW_FILE;
            file_bank(0);
        }
    }

    /* --- black keys: the tracks, the DRONE's stacks, the moves --- */
    for (int b = 0; b < 8; ++b) {
        if (!(kpress >> black_keys[b] & 1u)) continue;
        if (b >= VS_TRACKS) {                 /* 4-8: a stack, for the held DRONE step or the whole track */
            const unsigned sh = (unsigned)(b - VS_TRACKS) + 1u;
            char n[20]; scopy(n, "STACK ", sizeof n); scat(n, vs_shape_name(sh), sizeof n);
            if (ui.hold_key >= 0 && ui.hold_track == VS_DRONE_T) {
                uint8_t *e = &pat()->ext[VS_DRONE_T][ui.hold_step];
                *e = (uint8_t)((*e & 31u) | sh << 5); ui.hold_edit = 1; ui.knob_at = now; ui.knob_focus = 3;
            } else { vs_param_set(VS_DRONE_T, VS_WAVE, (int)sh * 16 + 8); if (!vs_running()) vs_trigger(VS_DRONE_T, 100); }
            vs_ui_notice(n, now, 900);
            continue;
        }
        if (held & (1u << VS_B_EDIT)) {
            st->mute ^= (uint8_t)(1u << b);
            continue;
        }
        if (held & (1u << VS_B_ARP)) {        /* ARP + black key: solo it (again: unsolo; others add) */
            ui.arp_used = 1;
            if (!ui.solo) ui.solo_mute = st->mute;
            ui.solo ^= (uint8_t)(1u << b);
            st->mute = ui.solo ? (uint8_t)(~ui.solo & 7u) : ui.solo_mute;
            char n[16]; scopy(n, vs_track_name((unsigned)b), sizeof n); scat(n, ui.solo >> b & 1u ? " SOLO" : " UNSOLO", sizeof n);
            vs_ui_notice(ui.solo ? n : "SOLO OFF", now, 900);
            continue;
        }
        ui.track = b;
        if (ui.view == VIEW_FILE) {           /* FILES: its sounds; again: hear it */
            if (ui.bank == b + 1) vs_trigger((unsigned)b, 100);
            else file_bank(b + 1);
            continue;
        }
        if (ui.keys) { if (!vs_running()) vs_trigger_note((unsigned)b, 100, 0); continue; }   /* KEYS: pick who plays */
        if (ui.live) {
            int acc = (held & (1u << VS_B_LFO)) != 0;
            if (acc) ui.lfo_used = 1;
            vs_trigger((unsigned)b, acc ? 127 : 100);
            if (vs_running()) vs_record_hit((unsigned)b, (unsigned)acc);
        } else if (ui.view == VIEW_SOUND || ui.view == VIEW_LFO || ui.view == VIEW_CORRUPT || ui.view == VIEW_MIX) {
            vs_trigger((unsigned)b, 100);             /* audition: hear the shaping, stopped or not */
        }
    }
    {   /* KEYS: a white key held keeps the synth's note open */
        unsigned down = 0;
        for (int i = 0; i < 16; ++i) down |= in->keys >> white_keys[i] & 1u;
        vs_hold(ui.keys && down ? 1u << ui.track : 0u);
    }
    unsigned perf = 0;
    if (in->keys >> black_keys[8] & 1u) perf |= VS_PERF_BLOOM;
    if (in->keys >> black_keys[9] & 1u) perf |= VS_PERF_ENTOMB;
    if (in->keys >> black_keys[10] & 1u) perf |= VS_PERF_DROWN;
    vs_perf(perf | (ui.possessed ? VS_PERF_DESCENT : 0u));
    if (perf == 7u && ui.perf != 7u) ui.seam_until = now + 2500u;   /* easter egg */
    if (perf & ~ui.perf) ui.punch_row = (uint8_t)((perf & ~ui.perf) >> 1);   /* PUNCH page: a punch key picks its row */
    ui.perf = perf;

    /* --- white keys: steps (on the FILES page, keys 1-4 are actions) --- */
    for (int i = 0; i < 16; ++i) {
        if (!(kpress >> white_keys[i] & 1u)) continue;
        if (ui.view == VIEW_FILE) { if (i < 4) file_action(i, now); }
        else if (ui.view == VIEW_SONG && !held) { if (i < 4) song_action(i, now); }
        else if (ui.view == VIEW_HOME && !(held & (1u << VS_B_HOME))) continue;   /* the room is for watching */
        else if (ui.view == VIEW_CORRUPT && !held) corrupt(i, now);      /* CORRUPT */
        else if (ui.view == VIEW_PUNCH) st->punch[st->current][ui.punch_row * 2 + (i >> 3)] ^= (uint8_t)(1u << (i & 7));
        else if (ui.view == VIEW_BEND && !held) {             /* a key bends its step, or straightens it */
            uint8_t *e = &pat()->ext[ui.track][ui.step_page * 16 + i];
            if (ui.track != VS_DRONE_T) *e = vs_bend_ext(*e, vs_bend_level(*e) == ui.brush ? 0 : ui.brush);
        }
        else if (ui.keys && !(held & ~(1u << VS_B_LFO))) {   /* KEYS: key i = scale note i */
            int acc = (in->buttons & (1u << VS_B_LFO)) != 0;
            if (acc) ui.lfo_used = 1;
            vs_trigger_note((unsigned)ui.track, acc ? 127 : 100, (unsigned)i);
            if (ui.live && vs_running()) vs_record_note((unsigned)ui.track, (unsigned)acc, (unsigned)i);
            char b[12], nm[6]; vs_note_name((unsigned)ui.track, (unsigned)i, nm);
            scopy(b, ui.live && vs_running() ? "REC " : "", sizeof b); scat(b, nm, sizeof b);
            vs_ui_notice(b, now, 500);
        }
        else step_press(i, held, now);
    }

    /* --- encoders --- */
    if (ui.view == VIEW_FILE) {
        if (ui.bank && ui.was_pat != vs_pattern_live()) sound_keep();   /* another pattern, another sound */
        /* SELECT or K1 moves through slots; K3/K4 edit the project name */
        int d = in->enc[0] + in->enc[2];
        if (d) { ui.file_cur = (ui.file_cur + (d > 0 ? 1 : -1) + VS_SLOTS) % VS_SLOTS; ui.confirm_key = -1; }
        if (in->enc[4]) { ui.name_pos += in->enc[4] > 0 ? 1 : -1; if (ui.name_pos < 0) ui.name_pos = 0; if (ui.name_pos >= VS_NAME_LEN) ui.name_pos = VS_NAME_LEN - 1; }
        if (in->enc[5]) name_char(in->enc[5] > 0 ? 1 : -1);
        ui.prev_buttons = in->buttons;
        vs_locks_prepare(); vs_lfo_tick(now);     /* the pattern plays on */
        return;
    }
    /* The mixer and bass pages: K1 picks the track, K2 sets it.
     * Map that onto the four-knob logic below, as if that track's knob turned.
     * (Sound, FX and GLOBAL show one category of four: K1-K4 turn them.) */
    struct vs_input mapped = *in;
    if (ui.view == VIEW_KEY) {                    /* K1 key, K2 scale, K3 octave, K4 track */
        if (in->enc[2]) vs_key_step(in->enc[2]);
        if (in->enc[3]) vs_scale_step(in->enc[3]);
        if (in->enc[4]) vs_octave((unsigned)ui.track, in->enc[4]);
        if (in->enc[5]) ui.track = (ui.track + (in->enc[5] > 0 ? 1 : -1) + VS_TRACKS) % VS_TRACKS;
        for (int k = 2; k < 6; ++k) mapped.enc[k] = 0;
        for (int k = 0; k < 4; ++k) if (in->enc[2 + k]) ui.knob_focus = (uint8_t)k;
    } else
    if (ui.view == VIEW_BEND) {                   /* K1 the bend the keys paint, K2 RANGE, K3 SLIDE, K4 track */
        uint8_t *b = st->bend[ui.track]; int e1 = in->enc[2], v;
        if (e1) { v = ui.brush + (e1 > 0 ? 1 : -1); if (!v) v = e1 > 0 ? 1 : -1; ui.brush = (int8_t)(v < -3 ? -3 : v > 3 ? 3 : v); }
        if (in->enc[3]) { v = b[0] + (in->enc[3] > 0 ? 1 : -1); b[0] = (uint8_t)(v < 1 ? 1 : v > 24 ? 24 : v); }
        if (in->enc[4]) { v = b[1] + accel(4, in->enc[4], now); b[1] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }
        if (in->enc[5]) ui.track = (ui.track + (in->enc[5] > 0 ? 1 : -1) + VS_TRACKS) % VS_TRACKS;
        for (int k = 0; k < 4; ++k) if (in->enc[2 + k]) { ui.knob_focus = (uint8_t)k; mapped.enc[2 + k] = 0; }
    } else
    if (ui.view == VIEW_CORRUPT) {                   /* CORRUPT: K1 track, K2 amount, K3 mode */
        if (in->enc[2]) { ui.track = (ui.track + (in->enc[2] > 0 ? 1 : -1) + VS_TRACKS) % VS_TRACKS; ui.cr_key = -1; }
        if (in->enc[3]) { int a = ui.cr_amount + (in->enc[3] > 0 ? 1 : -1); ui.cr_amount = (uint8_t)(a < 1 ? 1 : (a > 16 ? 16 : a)); }
        if (in->enc[4]) ui.cr_mode = (uint8_t)((ui.cr_mode + (in->enc[4] > 0 ? 1 : 6)) % 7);
        for (int k = 2; k < 6; ++k) mapped.enc[k] = 0;
        for (int k = 0; k < 3; ++k) if (in->enc[2 + k]) ui.knob_focus = (uint8_t)k;
    } else
    if (ui.view == VIEW_LINK) {                   /* what it takes from CUdGEL */
        static const uint8_t bit[4] = { VS_LINK_CLOCK, VS_LINK_PATTERN, 0, VS_LINK_MOVES };
        for (int k = 0; k < 4; ++k) {
            int d = in->enc[2 + k];
            mapped.enc[2 + k] = 0;
            if (!d) continue;
            ui.knob_focus = (uint8_t)k;
            if (k == 2) { int v = snap(st->mparam[VS_M_DKFROM], 12) + (d > 0 ? 12 : -12); vs_mparam_set(VS_M_DKFROM, v > 126 ? 126 : v < 6 ? 6 : v); }
            else st->link = (uint8_t)(d > 0 ? st->link | bit[k] : st->link & ~bit[k]);
        }
    } else
    if (ui.view == VIEW_MIX) {
        int pick = in->enc[2], d = in->enc[3];
        for (int k = 2; k < 6; ++k) mapped.enc[k] = 0;
        if (pick) { ui.mix_cur = (uint8_t)((ui.mix_cur + (pick > 0 ? 1 : 5)) % 6); if (ui.mix_cur < VS_TRACKS) ui.track = ui.mix_cur; }
        if (d) {
            static const uint8_t mp[3] = { VS_M_CHRET, VS_M_TRET, VS_M_OUT };
            d = accel(3, d, now);
            if (ui.mix_cur < VS_TRACKS) vs_param_set(ui.mix_cur, VS_LEVEL, st->param[ui.mix_cur][VS_LEVEL] + d);
            else vs_mparam_set(mp[ui.mix_cur - VS_TRACKS], st->mparam[mp[ui.mix_cur - VS_TRACKS]] + d);
        }
    }
    for (int k = 2; k < 6; ++k) if (mapped.enc[k]) ui.knob_at = now;
    in = &mapped;
    for (int k = 0; k < 4; ++k) if (in->enc[2 + k]) ui.knob_focus = (uint8_t)k;
    /* SELECT picks the track; on the sound and FX pages it turns the pages, like ENV/FX and OCT+/- */
    int turn = in->enc[6];
    if (in->enc[0]) {
        if (ui.hold_key >= 0) {                   /* a held step: how long its note is */
            uint8_t *e = &pat()->ext[ui.hold_track][ui.hold_step];
            int l = (*e & 31) + (in->enc[0] > 0 ? 1 : -1); l = l < 0 ? 0 : l > 31 ? 31 : l;
            *e = (uint8_t)((*e & ~31u) | (unsigned)l); pat()->steps[ui.hold_track][ui.hold_step] |= VS_STEP_ON;
            ui.hold_edit = 1; ui.knob_at = now; ui.knob_focus = 3;
        } else if (ui.view == VIEW_SOUND || ui.view == VIEW_FX) turn = in->enc[0];
        else ui.track = (ui.track + (in->enc[0] > 0 ? 1 : -1) + VS_TRACKS) % VS_TRACKS;
    }
    if (in->enc[1]) vs_mparam_set(VS_M_TEMPO, st->mparam[VS_M_TEMPO] + accel(1, in->enc[1], now));
    if (turn) {
        int d = turn > 0 ? 1 : -1;
        if (ui.view == VIEW_SOUND) ui.sound_page = (ui.sound_page + d + N_SOUND) % N_SOUND;
        else if (ui.view == VIEW_FX) ui.fx_page = (ui.fx_page + d + N_FX) % N_FX;
        else { ui.step_page += d; if (ui.step_page < 0) ui.step_page = 0; if (ui.step_page > 3) ui.step_page = 3; }
    }
    if (ui.hold_key >= 0) {        /* a held step: knobs lock that step's sound, or set its note */
        for (int k = 0; k < 4; ++k) {
            int d = in->enc[2 + k];
            if (!d) continue;
            int p = -1;                                       /* -1: the note */
            if (ui.view == VIEW_SOUND || ui.view == VIEW_HOME) p = SOUND_P(k);
            else if (ui.view == VIEW_SEQ && k < 3) p = quick_p(ui.hold_track, k);
            uint8_t *sp = &pat()->steps[ui.hold_track][ui.hold_step];
            *sp |= VS_STEP_ON;
            ui.hold_edit = 1;
            char b[24], nm[8];
            if (p < 0) {
                int n = (*sp >> 4) + (d > 0 ? 1 : -1);
                if (n < 0) n = 0;
                if (n > 15) n = 15;
                *sp = (uint8_t)((*sp & 0x0fu) | (unsigned)n << 4);
                vs_note_name((unsigned)ui.hold_track, (unsigned)n, nm);
                scopy(b, "NOTE ", sizeof b); scat(b, nm, sizeof b);
                if (!vs_running()) vs_trigger_note((unsigned)ui.hold_track, 100, (unsigned)n);
            } else {
                if (p == VS_WAVE && ui.hold_track == VS_LEAD_T) { vs_ui_notice("ONE TABLE FOR THE WHOLE TRACK", now, 1200); continue; }
                d = accel(2 + k, d, now);
                int v = vs_lock_get(st->current, (unsigned)ui.hold_step, (unsigned)ui.hold_track, (unsigned)p);
                if (v < 0) v = st->param[ui.hold_track][p];
                int stp = param_step(p);
                v = stp > 1 ? snap(v, stp) + (d > 0 ? stp : -stp) : v + d;
                v = v < 0 ? 0 : (v > 127 ? 127 : v);
                if (vs_lock_set(st->current, (unsigned)ui.hold_step, (unsigned)ui.hold_track, (unsigned)p, v) < 0) {
                    vs_ui_notice("LOCKS FULL (16)", now, 1200);
                    continue;
                }
                vs_value_format((unsigned)ui.hold_track, (unsigned)p, v, nm);
                scopy(b, "LOCK ", sizeof b); scat(b, PARAM_NAME(ui.hold_track, p), sizeof b);
                scat(b, " ", sizeof b); scat(b, nm, sizeof b);
            }
            vs_ui_notice(b, now, 900);
        }
    } else
    for (int k = 0; k < 4; ++k) {
        int d = in->enc[2 + k];
        if (!d) continue;
        if (ui.view == VIEW_LFO) {                             /* K1 DEST, K2 RATE, K3 DEPTH, K4 SHAPE */
            uint8_t *l = st->lfo[ui.track][ui.lfo_page];
            int dd = d > 0 ? 1 : -1;
            if (k == 0) do l[0] = (uint8_t)((l[0] + dd + VS_NPARAM + 1) % (VS_NPARAM + 1)); while (l[0] == VS_WAVE + 1 && ui.track == VS_LEAD_T);   /* not the TABLE */
            else if (k == 1) { int r = l[1] + dd; l[1] = (uint8_t)(r < 0 ? 0 : (r >= VS_LFO_RATES ? VS_LFO_RATES - 1 : r)); }
            else if (k == 2) { int v = l[2] + accel(4, d, now); l[2] = (uint8_t)(v < 0 ? 0 : (v > 127 ? 127 : v)); }
            else l[3] = (uint8_t)((l[3] + dd + VS_LFO_SHAPES) % VS_LFO_SHAPES);
            continue;
        }
        d = accel(2 + k, d, now);
        if (ui.view == VIEW_SOUND || ui.view == VIEW_HOME) {
            int p = SOUND_P(k), step = param_step(p);
            int v = st->param[ui.track][p];
            v = step > 1 ? snap(v, step) + (d > 0 ? step : -step) : v + d;
            vs_param_set((unsigned)ui.track, (unsigned)p, v);
        } else if (ui.view == VIEW_SONG) {
            struct vs_song_step *e = &st->song[ui.song_cur];
            int dd = d > 0 ? 1 : -1;
            if (k == 0) {                                      /* K1: which entry */
                ui.song_cur += dd;
                if (ui.song_cur < 0) ui.song_cur = 0;
                if (ui.song_cur >= st->song_len) ui.song_cur = st->song_len ? st->song_len - 1 : 0;
            } else if (k == 1 && st->song_len) {               /* K2: its pattern */
                e->pattern = (uint8_t)((e->pattern + dd + VS_PATTERNS) % VS_PATTERNS);
            } else if (k == 2 && st->song_len) {               /* K3: its bars */
                int b = e->bars + dd; e->bars = (uint8_t)(b < 1 ? 1 : (b > 64 ? 64 : b));
            } else if (k == 3) {                               /* K4: loop or stop at the end */
                st->song_stop = d > 0;
                vs_ui_notice(st->song_stop ? "SONG ENDS: STOP" : "SONG ENDS: LOOP", now, 900);
            }
        } else if (ui.view == VIEW_FX) {
            int p = ui.fx_page * 4 + k, step = mparam_step(p);
            int v = st->mparam[p];
            v = step > 1 ? snap(v, step) + (d > 0 ? step : -step) : v + d;
            vs_mparam_set((unsigned)p, v);
        } else if (ui.view == VIEW_GLO) {
            glo_edit(k, d, now);
        } else {                                   /* SEQ: quick sound shaping */
            int p = quick_p(ui.track, k), step = param_step(p);
            int v = st->param[ui.track][p];
            v = step > 1 ? snap(v, step) + (d > 0 ? step : -step) : v + d;
            vs_param_set((unsigned)ui.track, (unsigned)p, v);
        }
    }

    /* LIVE and playing: the grid pages along with the playhead, so a take can run all 64 steps */
    if (ui.live && vs_running() && ui.hold_key < 0) ui.step_page = (int)(vs_track_position((unsigned)ui.track) / 16u) & 3;
    vs_locks_prepare();
    vs_lfo_tick(now);
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

/* The talk with CUdGEL. He keeps the time: every 4.5 s a cue says which line is
 * due, and whose (its lowest bit: hers). One may get lost; after 10 s without
 * any she has her own lines again. */
enum { TALK_NONE, TALK_HIS, TALK_HERS };
static int talk_turn(uint32_t now)
{
    if (!ui.cue || now - ui.cue_at > 10000u || (ui.cue >> 1 & 63u) >= N_TALK) return TALK_NONE;
    return ui.cue & 1u ? TALK_HERS : TALK_HIS;
}
static int listening(uint32_t now) { return talk_turn(now) == TALK_HIS; }
static const char *her_talk(uint32_t now)                 /* 0: nobody to talk to */
{
    switch (talk_turn(now)) {
    case TALK_HERS: return talk_lines[ui.cue >> 1 & 63u];
    case TALK_HIS: return "...";
    default:                                              /* he stopped, a moment ago */
        if (!ui.cue || now - ui.cue_at - 10000u > 5000u) return 0;
        return vs_linked() ? "HE IS SLEEPING. SING SOFTLY." : "HE IS GONE. SHE SINGS ANYWAY.";
    }
}

/* What She Who Weeps says now. */
static const char *she_says(uint32_t now, int *speaking)
{
    struct vs_state *s = vs_state();
    *speaking = 1;
    if ((int32_t)(ui.seam_until - now) > 0) return "YOU FOUND THE SEAM.";
    if (ui.possessed) return "DOWN.\nAND DOWN.";
    if (ui.view == VIEW_CORRUPT) return ui.cr_key >= 0 ? "IT IS SPREADING.\nTOUCH IT AGAIN TO MAKE IT FORGET." : "GIVE IT A KEY.\nIT WILL ROT FROM THERE.";
    if (ui.perf & VS_PERF_DROWN) return "UNDER.\nALL OF IT.";
    if (ui.perf & VS_PERF_ENTOMB) return "STAY.\nSTAY.";
    if (ui.perf & VS_PERF_BLOOM) return "IT IS GROWING.";
    if (ui.saved_at && now - ui.saved_at < 4000u) return "IT WILL REMEMBER.";
    if (ui.loaded_at && now - ui.loaded_at < 4000u) return "IT REMEMBERS YOU.";
    if (s->current == 12) return "NOT THIS ONE.";
    if (s->mparam[VS_M_TEMPO] == 66) return "THE ROOM\nHAS CHANGED.";
    const char *talk = her_talk(now);
    if (talk) return talk;
    if (!vs_running()) {
        if (now - ui.stopped_at > 120000u) { *speaking = 0; return "Z Z Z"; }
        if (!ui.ever_played) return "SHE IS WAITING.\nPRESS PLAY.";
        return "LISTEN.\nIT IS STILL RINGING.";
    }
    if (!ui.line || now - ui.line_at > 9000u) {
        ui.line_next = (ui.line_next + 1 + (int)(vs_gfx_rand() % 5u)) % N_LINES;
        ui.line = her_lines[ui.line_next];
        ui.line_at = now;
    }
    return ui.line;
}

/* All drawing: red on black, big type (vs_draw.h). */
#include "vs_draw.h"

void vs_ui_leds(uint8_t out[41])
{
    for (int i = 0; i < 41; ++i) out[i] = 0;
    out[VS_B_PLAY] = (uint8_t)vs_running();
    out[VS_B_REC] = (uint8_t)ui.live;
    out[VS_B_SEQ] = ui.view == VIEW_SEQ || ui.view == VIEW_PUNCH || ui.view == VIEW_BEND;
    out[VS_B_ENV] = ui.view == VIEW_SOUND;
    out[VS_B_FX] = ui.view == VIEW_FX;
    out[VS_B_GLO] = ui.view == VIEW_GLO || ui.view == VIEW_LINK || (ui.view == VIEW_SONG && (ui.frame & 4u));
    out[VS_B_SAVE] = ui.view == VIEW_FILE;
    out[VS_B_HOME] = ui.view == VIEW_HOME;
    out[VS_B_SCL] = ui.view == VIEW_CORRUPT;
    out[VS_B_EDIT] = ui.keys;
    out[VS_B_ARP] = ui.view == VIEW_MIX;
    out[VS_B_LFO] = ui.possessed ? (ui.frame & 2u) != 0 : ui.view == VIEW_LFO;
    struct vs_pattern *p = pat();
    unsigned pos = vs_track_position((unsigned)ui.track);
    for (int i = 0; i < 16; ++i) {
        int s = ui.step_page * 16 + i;
        int on = s < track_len(ui.track) && (p->steps[ui.track][s] & VS_STEP_ON);
        if (ui.view == VIEW_BEND) on = ui.track != VS_DRONE_T && vs_bend_level(p->ext[ui.track][s]);
        if (ui.view == VIEW_PUNCH) on = vs_state()->punch[vs_state()->current][ui.punch_row * 2 + (i >> 3)] >> (i & 7) & 1, s = i, pos = vs_lane_now() >> 4;
        if (vs_running() && (int)pos == s) on = !on;
        out[14 + white_keys[i]] = (uint8_t)on;
    }
    out[14 + black_keys[ui.track]] = 1;
}
