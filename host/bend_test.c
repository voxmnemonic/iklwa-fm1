/* Host test: pitch bends. By hand, in the pattern, recorded, on the MIDI
 * wheel: how far they go, how long they take, and that they come back. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../engine/vs_engine.c"
#include "../ui/vs_ui.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)
static uint32_t now; static struct vs_input in;
static int32_t buf[256];
static double now_st(unsigned t) { return bend_mul[t] ? 12 * log2(bend_mul[t] / 262144.0) : 0; }   /* as played, in semitones */
static void ms(int n) { for (int i = 0; i < n; i += 3) { vs_render(buf, 128); now += 3; if (i % 12 == 0) { vs_ui_update(&in, now); memset(in.enc, 0, sizeof in.enc); } } }
static void tap(int b) { in.buttons |= 1u << b; ms(24); in.buttons &= ~(1u << b); ms(24); }
static void hold(int b, int n) { in.buttons |= 1u << b; ms(n); }
int main(void)
{
    static const uint8_t white[16] = { 0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26 }, black[3] = { 1,3,5 };
    vs_engine_init(); vs_engine_new_project(); vs_engine_apply_all(); vs_ui_init(0);
    ms(14100); tap(VS_B_EDIT);
    uint8_t tune[VS_TRACKS]; for (int t = 0; t < VS_TRACKS; ++t) tune[t] = st.param[t][VS_TUNE];
    /* by hand, every track, at every RANGE */
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        in.keys = 1u << black[t]; ms(24); in.keys = 0; ms(24);
        for (int r = 1; r <= 24; ++r) for (int up = 0; up < 2; ++up) {
            st.bend[t][0] = (uint8_t)r; st.bend[t][1] = 20;
            hold(up ? VS_B_OCT_UP : VS_B_OCT_DOWN, 900);
            CHECK(fabs(now_st(t) - (up ? r : -r)) < 0.02, "track %u range %d bends to %.3f", t, up ? r : -r, now_st(t));
            in.buttons = 0; ms(900);
            CHECK(!bend_mul[t], "track %u stays %.3f off after a bend", t, now_st(t));
        }
        CHECK(st.param[t][VS_TUNE] == tune[t] && st.current == 0, "holding OCT did what a tap does");
    }
    tap(VS_B_OCT_UP); CHECK(st.param[VS_DRONE_T][VS_TUNE] > tune[VS_DRONE_T], "a tap on KEYS is no longer an octave"); tap(VS_B_OCT_DOWN); tap(VS_B_EDIT); tap(VS_B_EDIT);
    /* SLIDE is how long it takes, from a flick to a second and more; and it always gets there */
    int took[3];
    for (int k = 0; k < 3; ++k) {
        st.bend[0][0] = 12; st.bend[0][1] = (uint8_t)(k * 127 / 2); int n = 0;
        vs_bend(0, 1); while (now_st(0) < 11 && n < 9000) { vs_render(buf, 128); n += 3; }
        took[k] = n; for (int i = 0; i < 4000; ++i) vs_render(buf, 128);
        CHECK(fabs(now_st(0) - 12) < 0.01, "SLIDE %d stops at %.3f", st.bend[0][1], now_st(0));
        vs_bend(0, 0); for (int i = 0; i < 4000; ++i) vs_render(buf, 128);
        CHECK(!bend_mul[0], "SLIDE %d never comes home", st.bend[0][1]);
    }
    printf("an octave, but for a semitone: %d, %d and %d ms at SLIDE 0, 63 and 127\n", took[0], took[1], took[2]);
    CHECK(took[0] < 40 && took[1] > 150 && took[2] > 1200 && took[2] < 5000, "SLIDE is off");
    st.bend[0][1] = 0;
    /* the MIDI wheel, alone and with the hand: no further than three octaves */
    vs_midi_bend(0, -8192); ms(300); CHECK(fabs(now_st(0) + 12) < 0.01, "wheel down: %.3f", now_st(0));
    vs_midi_bend(0, 4096); ms(300); CHECK(fabs(now_st(0) - 6) < 0.01, "wheel half up: %.3f", now_st(0));
    st.bend[0][0] = 24; vs_midi_bend(0, 8191); vs_bend(0, 1); for (int i = 0; i < 200; ++i) vs_render(buf, 128);
    CHECK(now_st(0) > 35.9 && now_st(0) < 36.1, "wheel and hand: %.3f", now_st(0));
    vs_midi_bend(0, 0); vs_bend(0, 0); ms(600); CHECK(!bend_mul[0], "the wheel's middle is not straight");
    /* a level on a step: every one survives its byte, and leaves the length alone */
    for (int l = -3; l <= 3; ++l) { uint8_t e = vs_bend_ext(0xff, l); CHECK(vs_bend_level(e) == l && (e & 31) == 31, "level %d comes back as %d", l, vs_bend_level(e)); }
    /* in the pattern: hold a step, tap OCT; the step itself needn't play */
    st.bend[0][0] = 7; in.keys = 1u << black[0]; ms(24); in.keys = 0; ms(24);
    struct vs_pattern *p = &st.pattern[st.current]; memset(p, 0, sizeof *p); p->length[0] = p->length[1] = p->length[2] = 16;
    p->steps[0][0] = VS_STEP_ON; p->ext[0][0] = 15;
    in.keys = 1u << white[8]; ms(24); tap(VS_B_OCT_UP); tap(VS_B_OCT_UP); tap(VS_B_OCT_UP); tap(VS_B_OCT_UP); in.keys = 0; ms(24);
    in.keys = 1u << white[12]; ms(24); tap(VS_B_OCT_DOWN); tap(VS_B_OCT_DOWN); in.keys = 0; ms(24);
    CHECK(vs_bend_level(p->ext[0][8]) == 3 && vs_bend_level(p->ext[0][12]) == -2, "steps have %d and %d", vs_bend_level(p->ext[0][8]), vs_bend_level(p->ext[0][12]));
    CHECK((p->steps[0][8] & VS_STEP_ON) && p->steps[0][4] == 0, "holding a step did not keep it on");
    /* the BEND page: a key bends its step without a note, and again straightens it */
    tap(VS_B_SEQ); tap(VS_B_SEQ); for (int k = 0; k < 3; ++k) { in.keys = 1u << white[k ? 5 : 4]; ms(24); in.keys = 0; ms(24); }
    CHECK(vs_bend_level(p->ext[0][4]) == 3 && !p->steps[0][4] && !vs_bend_level(p->ext[0][5]), "the BEND page paints %d", vs_bend_level(p->ext[0][4]));
    tap(VS_B_SEQ);
    vs_transport(1); double got[16] = { 0 };
    for (int i = 0; i < 1300; ++i) { vs_render(buf, 128); if (vs_running()) got[pos_view[0]] = now_st(0); }
    printf("steps:"); for (int i = 0; i < 16; ++i) printf(" %.1f", got[i]); printf("\n");
    CHECK(fabs(got[4] - 7) < 0.05 && fabs(got[7]) < 0.01 && fabs(got[8] - 7) < 0.05 && fabs(got[9]) < 0.05 && fabs(got[12] + 2) < 0.05, "the pattern's bends are off");
    /* REC: a held bend goes into the steps that pass */
    memset(p->ext, 0, sizeof p->ext); tap(VS_B_REC); hold(VS_B_OCT_DOWN, 900); in.buttons = 0; ms(300); tap(VS_B_REC);
    int n = 0; for (int i = 0; i < 16; ++i) n += vs_bend_level(p->ext[0][i]) == -3;
    printf("recorded on %d steps\n", n); CHECK(n >= 4 && n <= 9, "recorded on %d steps", n);
    vs_transport(0); ms(900); CHECK(!bend_mul[0], "stopped, but still bent");
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("bends OK\n"); return 0;
}
