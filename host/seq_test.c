/* Host test: note lengths, held drones, ducks, the punch-in lane. */
#include <stdio.h>
#include <stdlib.h>
#include "../engine/vs_engine.h"
#define B 64
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); ++fails; } } while (0)
static int32_t b[2 * B];
static double env[4096]; static int ne;
static void run(double steps, double per)      /* the level of each `per`-th of a step (7350 samples at 90 BPM) */
{
    ne = 0; double left = steps * 7350, w = 0, e = 0; long n = 0;
    while (left > 0) { vs_render(b, B); for (int i = 0; i < 2 * B; ++i) { e += abs(b[i] >> 8); ++n; } left -= B; w += B;
        if (w >= per * 7350) { env[ne++] = e / (double)n / 32768; e = 0; n = 0; w -= per * 7350; } }
}
static void fresh(void)
{
    vs_transport(0); vs_render(b, B); vs_transport(0); vs_render(b, B);
    vs_engine_new_project();
    vs_mparam_set(VS_M_TRET, 0); vs_mparam_set(VS_M_CHRET, 0); vs_mparam_set(VS_M_DKDEPTH, 0);
    for (unsigned t = 0; t < 3; ++t) { vs_param_set(t, VS_REL, 10); vs_param_set(t, VS_ATK, 0); vs_param_set(t, VS_SUS, 127); vs_param_set(t, VS_GATE, 127); }
}
int main(void)
{
    vs_engine_init(); struct vs_state *s = vs_state();
    fresh(); s->pattern[0].steps[1][0] = VS_STEP_ON; s->pattern[0].ext[1][0] = 3;      /* four steps */
    vs_transport(1); run(16, 1);
    printf("length 4: %.3f %.3f %.3f %.3f | %.3f %.3f\n", env[0], env[1], env[2], env[3], env[5], env[6]);
    CHECK(env[3] > 0.02 && env[5] < 0.002, "a note is as long as it says");
    fresh(); s->pattern[0].steps[2][0] = VS_STEP_ON; s->pattern[0].ext[2][0] = VS_LEN_HOLD; s->pattern[0].length[2] = 64;
    vs_transport(1); run(60, 1);
    CHECK(env[55] > 0.02, "a held drone holds"); vs_transport(0); run(8, 1); CHECK(env[6] < 0.002, "STOP lets it go");
    fresh(); s->pattern[0].steps[2][0] = VS_STEP_ON; s->pattern[0].ext[2][0] = VS_LEN_HOLD;
    vs_mparam_set(VS_M_DKDEPTH, 127); vs_param_set(2, VS_DUCK, 127); vs_param_set(2, VS_X2, 0); vs_mparam_set(VS_M_DKFROM, 30);   /* KICK */
    vs_transport(1); run(8, 1); double full = env[6]; vs_duck_hit(0, 127); run(1, 0.125);
    printf("duck: %.3f, on the kick %.4f, then %.3f\n", full, env[0], env[7]);
    CHECK(env[0] < full * 0.35, "the kick pushes it down"); run(8, 1); CHECK(env[7] > full * 0.8, "and it comes back");
    vs_duck_hit(1, 127); run(1, 0.125); CHECK(env[0] > full * 0.6, "FROM KICK ignores the snare");
    fresh(); s->punch[0][2] = 1u << 4;                                                  /* ENTOMB on step 5 */
    vs_transport(1); run(4.5, 1); CHECK(vs_perf_now() == VS_PERF_ENTOMB, "the lane plays its move"); run(1, 1); CHECK(vs_perf_now() == 0, "for its step");
    /* a held drone keeps its own locks while BASS locks step after step */
    fresh(); vs_param_set(2, VS_CUT, 40); vs_param_set(2, VS_X2, 0); vs_param_set(0, VS_LEVEL, 0); s->pattern[0].length[2] = 64;
    s->pattern[0].steps[2][0] = VS_STEP_ON; s->pattern[0].ext[2][0] = VS_LEN_HOLD; vs_lock_set(0, 0, 2, VS_LEVEL, 60);
    for (unsigned i = 1; i < 15; ++i) { s->pattern[0].steps[0][i] = VS_STEP_ON; vs_lock_set(0, i, 0, VS_CUT, (int)(20 + i)); }
    vs_engine_apply_all(); vs_locks_prepare(); vs_transport(1);
    for (int i = 0; i < 2; ++i) { double lo = 1; for (int k = 0; k < 14; ++k) { vs_locks_prepare(); run(0.5, 0.5); if (i && env[0] < lo) lo = env[0]; }
        if (i) { printf("a locked drone under BASS's locks: %.3f at least\n", lo); CHECK(lo > 0.01, "another track's locks took over a held note"); } }
    if (fails) return 1;
    puts("sequencer: all checks passed"); return 0;
}
