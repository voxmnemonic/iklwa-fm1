/* Host test: HOME's knobs. The selected track's FILTER, OCT to the TANK's
 * UNDERTOW and back, a held OCT still a bend, and what the pictures read. */
#include <stdio.h>
#include <string.h>
#include "../engine/vs_engine.h"
#include "../ui/vs_ui.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)
static uint32_t now; static struct vs_input in; static int32_t buf[256];
static void ms(int n) { for (int i = 0; i < n; i += 3) { vs_render(buf, 128); now += 3; if (i % 12 == 0) { vs_ui_update(&in, now); memset(in.enc, 0, sizeof in.enc); } if (i % 60 == 0) vs_ui_draw(now); } }
static void tap(int b) { in.buttons |= 1u << b; ms(24); in.buttons = 0; ms(24); }
static void knob(int k, int d) { ms(300); in.enc[2 + k] = (int16_t)d; ms(24); }
int main(void)
{
    static const uint8_t black[3] = { 1, 3, 5 }, tank[3] = { VS_M_TDRIVE, VS_M_REGEN, VS_M_SINK };
    vs_engine_init(); vs_ui_init(0);
    struct vs_state *s = vs_state();
    ms(6100); tap(VS_B_HOME);
    for (int t = 0; t < VS_TRACKS; ++t) {
        in.keys = 1u << black[t]; ms(24); in.keys = 0; ms(24);
        for (int k = 0; k < 4; ++k) {
            struct vs_state was = *s; const int step = t == VS_LEAD_T && k == 3 ? 39 : 1;   /* TYPE: to the middle of the next */
            knob(k, 1); const int d = s->param[t][VS_CUT + k] - was.param[t][VS_CUT + k];
            CHECK(d > 0 && d <= step, "track %d K%d moved its setting by %d", t, k + 1, d);
            was.param[t][VS_CUT + k] = s->param[t][VS_CUT + k];
            CHECK(!memcmp(&was, s, sizeof was), "track %d K%d changed something else too", t, k + 1);
        }
    }
    tap(VS_B_OCT_UP);
    for (int k = 0; k < 4; ++k) {
        struct vs_state was = *s; knob(k, 1);
        if (k < 3) { CHECK(s->mparam[tank[k]] == was.mparam[tank[k]] + 1, "UNDERTOW K%d did not turn", k + 1); was.mparam[tank[k]] = s->mparam[tank[k]]; }
        CHECK(!memcmp(&was, s, sizeof was), "UNDERTOW K%d changed something else", k + 1);
    }
    /* a held OCT bends, and does not flip the knobs */
    in.buttons = 1u << VS_B_OCT_UP; ms(1500); CHECK(vs_bend_now(VS_DRONE_T) > 0, "a held OCT no longer bends on HOME"); in.buttons = 0; ms(900);
    { const int v = s->mparam[VS_M_REGEN]; knob(1, 1); CHECK(s->mparam[VS_M_REGEN] == v + 1, "holding OCT flipped the knobs"); }
    tap(VS_B_OCT_DOWN);
    { const int v = s->param[VS_DRONE_T][VS_CUT]; knob(0, -1); CHECK(s->param[VS_DRONE_T][VS_CUT] == v - 1, "OCT does not come back to the filter"); }
    /* the moving line: the cutoff itself, as the envelope takes it */
    s->param[VS_BASS_T][VS_CUT] = 20; vs_param_set(VS_BASS_T, VS_ENVAMT, 120); vs_param_set(VS_BASS_T, VS_FSUS, 0); vs_param_set(VS_BASS_T, VS_FDEC, 40); vs_param_set(VS_BASS_T, VS_SUS, 127);
    vs_hold(1); vs_trigger_note(VS_BASS_T, 100, 0);
    unsigned hi = 0; for (int i = 0; i < 100; ++i) { vs_render(buf, 128); if (vs_cut_now(0) > hi) hi = vs_cut_now(0); }
    CHECK(hi > 60 && hi < 128, "the envelope takes the line to %u", hi);
    /* every face, every value the pictures take: under ASan */
    tap(VS_B_PLAY);
    for (int v = 0; v < 128; v += 9) {
        for (int k = 0; k < 3; ++k) { vs_mparam_set(tank[k], v); vs_param_set((unsigned)k, VS_CUT, v); vs_param_set((unsigned)k, VS_RES, 127 - v); vs_param_set((unsigned)k, VS_DUCKCUT, v); }
        in.buttons = v % 2 ? 1u << VS_B_LFO : 0; for (int i = 0; i < 40; ++i) { vs_ui_update(&in, now); vs_render(buf, 128); vs_ui_draw(now); now += 277; }
    }
    if (fails) return 1;
    puts("HOME: all checks passed");
    return 0;
}
