/* Host test: every pattern has its own sound. An edit stays in its pattern;
 * while playing, tracks, LEAD's table and effects all change on the pattern's
 * first step, without a click; a copy takes the sound along; FILES keeps up. */
#include <stdio.h>
#include <string.h>
#include "../engine/vs_engine.c"
#include "../ui/vs_ui.h"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)
static struct vs_input in; static uint32_t now = 10000; static int32_t b[256], last; static int jump, late, flips;
static uint8_t was;
static void ms(int n)                                    /* a control loop every third block, as slow as the FM-1's gets */
{
    for (int i = 0; i < n; i += 3) {
        vs_render(b, 128); now += 3;
        if (st.current != was) { was = st.current; ++flips; if (kit_now != was) ++late; }
        for (int k = 0; k < 256; k += 2) { int d = iabs(b[k] - last); if (d > jump) jump = d; last = b[k]; }
        if (i % 9 == 0) { vs_ui_update(&in, now); memset(in.enc, 0, sizeof in.enc); }
    }
}
static void press(int k) { in.keys = 1u << k; ms(27); in.keys = 0; ms(27); }
static void tap(int x) { in.buttons = 1u << x; ms(27); in.buttons = 0; ms(27); }
static void pick(unsigned q) { vs_pattern_select(q); ms(30); }
int main(void)
{
    vs_engine_init(); vs_engine_new_project(); vs_engine_apply_all(); vs_ui_init(0);
    /* started over the link while the words still scroll: the sound changes all the same */
    st.kit[1].param[0][VS_CUT] = 99; vs_transport(1); ms(300); vs_pattern_select(1); ms(4000);
    CHECK(st.current == 1 && coef[0].cut == 99 << 16, "no new sound during the intro");
    vs_transport(0); ms(30); vs_transport(0); vs_engine_new_project(); vs_engine_apply_all(); was = 0; ms(10500);
    /* stopped: three patterns, three sounds */
    static const uint8_t cut[3] = { 20, 60, 110 }, table[3] = { 5, 57, 122 }, regen[3] = { 10, 60, 100 };
    for (unsigned q = 0; q < 3; ++q) {
        pick(q);
        vs_param_set(0, VS_CUT, cut[q]); vs_param_set(1, VS_WAVE, table[q]); vs_param_set(2, VS_LEVEL, 30 + 40 * (int)q); vs_mparam_set(VS_M_REGEN, regen[q]);
        st.lfo[2][0][0] = VS_PAN + 1; st.lfo[2][0][2] = (uint8_t)(40 + q); st.bend[0][0] = (uint8_t)(3 + q);
        for (unsigned i = 0; i < 16; i += 4) st.pattern[q].steps[0][i] = st.pattern[q].steps[1][i] = VS_STEP_ON;
        ms(60);
    }
    for (unsigned q = 0; q < 3; ++q) {
        pick(q);
        CHECK(st.param[0][VS_CUT] == cut[q] && st.param[1][VS_WAVE] == table[q] && st.mparam[VS_M_REGEN] == regen[q] && st.lfo[2][0][2] == 40 + q && st.bend[0][0] == 3 + q,
              "pattern %u did not keep its sound", q + 1);
        CHECK(coef[0].cut == cut[q] << 16 && wt_built[wt_now] == table[q] * VS_TABLES >> 7, "pattern %u does not sound like itself", q + 1);
    }
    pick(3); CHECK(st.param[0][VS_CUT] == default_kit[0][VS_CUT], "a pattern nobody touched changed");
    CHECK(vs_state_valid(&st), "the state is not valid");
    /* playing, by hand: on the step, not before, not after */
    pick(0); vs_mparam_set(VS_M_TEMPO, 200); vs_transport(1); ms(100); late = flips = 0;
    for (unsigned q = 1; q < 6; ++q) {
        vs_pattern_select(q % 3); ms(30); CHECK(coef[0].cut == cut[(q - 1) % 3] << 16, "it changed before the bar was over");
        ms(1300); CHECK(st.current == q % 3 && st.param[0][VS_CUT] == cut[q % 3], "pattern %u is not in", q % 3 + 1);
    }
    /* and in a song, a bar each, while TEMPO moves */
    for (unsigned q = 0; q < 3; ++q) st.song[q] = (struct vs_song_step){ (uint8_t)q, 1 };
    st.song_len = 3; st.song_on = 1; vs_transport(0); ms(30); vs_transport(1);
    for (int i = 0; i < 24; ++i) { ms(500); vs_mparam_set(VS_M_TEMPO, 200 + i % 2 * 50); }
    printf("%d changes while playing, %d late\n", flips, late);
    CHECK(flips > 12 && !late, "a sound came late");
    CHECK(m.step_q8 == 169344000u / st.mparam[VS_M_TEMPO], "TEMPO did not carry over");
    for (unsigned q = 0; q < 3; ++q) CHECK(q == kit_live || (st.kit[q].param[0][VS_CUT] == cut[q] && st.kit[q].fx[VS_M_REGEN] == regen[q]), "the song moved pattern %u's settings", q + 1);
    st.song_on = 0; vs_transport(0); ms(30); vs_transport(0); ms(300);
    /* no click: a low drone held across the change, loud to quiet, dry */
    vs_engine_new_project(); vs_engine_apply_all(); was = 0;
    for (unsigned q = 0; q < 2; ++q) {
        pick(q); vs_mparam_set(VS_M_TRET, 0); vs_mparam_set(VS_M_CHRET, 0); vs_mparam_set(VS_M_DKDEPTH, 0); vs_param_set(2, VS_LEVEL, q ? 10 : 120); vs_param_set(2, VS_DRIVE, 0);
        vs_param_set(2, VS_X3, 0); vs_param_set(2, VS_CUT, 15); vs_param_set(2, VS_ENVAMT, 64);
    }
    st.pattern[0].steps[2][0] = VS_STEP_ON; st.pattern[0].ext[2][0] = VS_LEN_HOLD;
    pick(0); vs_transport(1); ms(2000); jump = 0; ms(1500); const int normal = jump; vs_pattern_select(1); while (st.current != 1) { jump = 0; ms(3); }
    printf("largest step between samples before the change %d, at it %d\n", normal, jump);
    CHECK(jump < normal * 2, "the change clicks");
    vs_transport(0); ms(300);
    /* EDIT + OCT+ copies the sound with the pattern */
    vs_param_set(0, VS_CUT, 33); in.buttons = 1u << VS_B_EDIT; ms(27); in.buttons |= 1u << VS_B_OCT_UP; ms(27); in.buttons = 0; ms(27);
    CHECK(st.kit[2].param[0][VS_CUT] == 33 && st.kit[3].param[0][VS_CUT] != 33, "the copy left the sound behind");
    /* BACK in a list of sounds: this pattern's, also when it changed under the list */
    pick(0); vs_param_set(0, VS_CUT, 44); pick(1); tap(VS_B_SAVE); press(1); pick(0); press(6);
    CHECK(st.param[0][VS_CUT] == 44, "BACK gave another pattern's sound (%d)", st.param[0][VS_CUT]);
    if (fails) { printf("%d failed\n", fails); return 1; }
    puts("pattern sounds: all checks passed"); return 0;
}
