/* Host test: the tracks' own sounds. Every built-in is in range, about as loud
 * as the shipped one and plainly different from it; and the FILES page's four
 * lists save, load, clear and go BACK from the panel. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../engine/vs_engine.c"
#include "../ui/vs_ui.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)

static double loud(unsigned t, double *peak, int busy)          /* a bar and a half of notes, dry, in dB */
{
    static int32_t b[256]; double e = 0; long n = 0; *peak = 0;
    vs_engine_new_project(); vs_engine_apply_all();
    st.mute = (uint8_t)(7u & ~(1u << t)); vs_mparam_set(VS_M_TRET, 0); vs_mparam_set(VS_M_DKDEPTH, 0);
    struct vs_sound s; vs_sound_builtin(t, (unsigned)busy, &s); vs_sound_set(t, &s);
    for (int i = 0; i < 16; i += 4) { st.pattern[0].steps[t][i] = (uint8_t)(VS_STEP_ON | (unsigned)(i / 4) << 4); st.pattern[0].ext[t][i] = t == VS_DRONE_T ? 3 : 1; }
    vs_transport(1);
    for (int i = 0; i < 2000; ++i) {
        vs_lfo_tick((uint32_t)i * 3u); vs_render(b, 128);
        for (int k = 0; k < 256; ++k) { double x = b[k] / 8388608.0; if (i > 200) { e += x * x; ++n; } if (fabs(x) > *peak) *peak = fabs(x); }
    }
    vs_transport(0); for (int i = 0; i < 1500; ++i) vs_render(b, 128);
    return 10 * log10(e / n + 1e-12);
}

/* the panel */
static const uint8_t white[4] = { 0, 2, 4, 6 }, black[3] = { 1, 3, 5 };
static struct vs_sound mem[VS_TRACKS * VS_SLOTS]; static uint8_t have[VS_TRACKS * VS_SLOTS];
static int io(unsigned n, struct vs_sound *s, int act)
{
    if (act == VS_SND_READ) { if (!have[n]) return -1; *s = mem[n]; return 0; }
    have[n] = act == VS_SND_WRITE; if (have[n]) mem[n] = *s;
    return 0;
}
static int projects_saved;
static int ok(void) { return 0; }
static int slot_ok(unsigned i) { (void)i; ++projects_saved; return 0; }
static int cleared; static int slot_clear(unsigned i) { (void)i; ++cleared; return 0; }
static int info(unsigned i, char nm[13]) { (void)i; nm[0] = 0; return 0; }
static struct vs_input in; static uint32_t now = 10000;
static void go(void) { vs_ui_update(&in, now); memset(in.enc, 0, sizeof in.enc); vs_ui_draw(now); now += 24; }
static void tap(int b) { in.buttons = 1u << b; go(); in.buttons = 0; go(); }
static void key(int k) { in.keys = 1u << k; go(); in.keys = 0; go(); now += 200; }
static void turn(int e, int d) { for (int i = 0; i < (d < 0 ? -d : d); ++i) { in.enc[e] = d < 0 ? -1 : 1; go(); } }

int main(void)
{
    vs_engine_init();
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        double pk, ref = 0;
        for (unsigned i = 0; i < VS_BUILTIN; ++i) {
            struct vs_sound s; CHECK(vs_sound_builtin(t, i, &s), "%u.%u is missing", t, i);
            const double l = loud(t, &pk, (int)i); if (!i) ref = l;
            printf("%-5s %.12s %6.1f dB, peak %.2f\n", vs_track_name(t), s.name, l, pk);
            CHECK(vs_state_valid(&st), "%.12s is out of range", s.name);
            CHECK(fabs(l - ref) < (s.param[VS_SUS] < 90 && t != VS_DRONE_T ? 6 : 3.5), "%.12s is %.1f dB off the shipped sound", s.name, l - ref);
            CHECK(pk < 0.97, "%.12s peaks at %.2f", s.name, pk);
        }
        struct vs_sound s; CHECK(!vs_sound_builtin(t, VS_BUILTIN, &s), "one too many");
    }
    vs_engine_new_project(); vs_engine_apply_all();
    const struct vs_ui_hooks h = { ok, slot_ok, slot_ok, slot_clear, info, io };
    vs_ui_init(&h); go(); key(white[0]);
    vs_pattern_select(0); st.pattern[0].steps[1][5] = 0x31;
    tap(VS_B_SAVE); key(black[1]);                             /* FILES, LEAD's sounds */
    vs_param_set(1, VS_CUT, 11); st.lfo[1][0][0] = VS_PAN + 1; st.bend[1][0] = 7;
    turn(2, 7); turn(5, 1); key(white[1]);                     /* slot 8, a letter, save */
    CHECK(have[16 + 7] && mem[16 + 7].param[VS_CUT] == 11 && mem[16 + 7].name[0] == 'M', "it saved %d, %.12s", have[16 + 7], mem[16 + 7].name);
    CHECK(!projects_saved, "saving a sound saved a project");
    turn(2, -7); key(white[0]);                                /* load the first built-in over it */
    CHECK(st.param[1][VS_CUT] == default_kit[1][VS_CUT] && !st.lfo[1][0][0] && st.bend[1][0] == 12, "the built-in did not load");
    CHECK(st.pattern[0].steps[1][5] == 0x31, "loading a sound touched the pattern");
    turn(2, 7); key(white[0]);
    CHECK(st.param[1][VS_CUT] == 11 && st.lfo[1][0][0] == VS_PAN + 1 && st.bend[1][0] == 7, "the saved one did not come back whole");
    vs_param_set(1, VS_CUT, 99); tap(VS_B_OCT_UP); tap(VS_B_OCT_DOWN);   /* leave the list and return: BACK is what it was then */
    turn(2, -1); key(white[0]); CHECK(st.param[1][VS_CUT] == 99, "an empty slot loaded something");
    turn(2, -3); key(white[0]); CHECK(st.param[1][VS_CUT] == builtins[1][2].param[VS_CUT], "place 4 is %d", st.param[1][VS_CUT]);
    key(white[3]); CHECK(st.param[1][VS_CUT] == 99, "BACK gave %d", st.param[1][VS_CUT]);
    /* over a built-in: asks first; clearing brings the built-in back */
    key(white[1]); CHECK(!have[16 + 3], "saved over a built-in without asking");
    key(white[1]); CHECK(have[16 + 3], "the second press did not save");
    key(white[2]); key(white[2]); CHECK(!have[16 + 3], "it did not clear");
    key(white[0]); CHECK(st.param[1][VS_CUT] == builtins[1][2].param[VS_CUT], "the built-in is not back");
    tap(VS_B_OCT_UP); key(white[0]); CHECK(st.param[2][VS_CUT] == default_kit[2][VS_CUT], "OCT+ is not the DRONE");
    tap(VS_B_OCT_UP); tap(VS_B_SAVE); CHECK(projects_saved, "past the DRONE are not the projects");
    /* the stock project: in the last slot, whole and valid, and it stays */
    st.slot = 0xff; tap(VS_B_SEQ); tap(VS_B_SAVE);
    turn(2, 15); key(white[0]);
    CHECK(!memcmp(st.name, vs_stock_name(0), VS_NAME_LEN) && st.slot == 15 && vs_state_valid(&st), "the stock project loaded as %.12s in %u", st.name, st.slot);
    unsigned used[VS_TRACKS] = { 0 };
    for (unsigned q = 0; q < st.song_len; ++q) {
        CHECK(vs_state_valid(&st) && st.song[q].pattern == q, "the song skips pattern %u", q + 1);
        static int32_t out[256];
        vs_pattern_select(q); for (int i = 0; i < 3; ++i) { vs_lfo_tick(now += 20); vs_render(out, 128); }
        for (unsigned t = 0; t < VS_TRACKS; ++t) {
            unsigned on = 0; for (unsigned k = 0; k < st.pattern[q].length[t]; ++k) on += st.pattern[q].steps[t][k] & 1u;
            CHECK(on && !(st.pattern[q].length[t] & 7u), "stock pattern %u: %s has %u notes in %u steps", q + 1, vs_track_name(t), on, st.pattern[q].length[t]);
            for (unsigned i = 0; i < VS_BUILTIN; ++i) { struct vs_sound s; vs_sound_builtin(t, i, &s); if (!memcmp(s.param, st.param[t], 12)) used[t] |= 1u << i; }
        }
        for (unsigned a = 0; a < q; ++a) CHECK(memcmp(&st.kit[a], &st.kit[q], sizeof st.kit[a]), "patterns %u and %u sound the same", a + 1, q + 1);
    }
    for (unsigned t = 0; t < VS_TRACKS; ++t) CHECK(used[t] == (1u << VS_BUILTIN) - 1u, "%s: the stock project plays sounds %x only", vs_track_name(t), used[t]);
    key(white[2]); key(white[2]); CHECK(!cleared, "a stock project was cleared");
    projects_saved = 0; key(white[1]); CHECK(!projects_saved, "saved over a stock project without asking");
    key(white[1]); CHECK(projects_saved, "the second press did not save");
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("sounds OK\n"); return 0;
}
