/* Host test: BASS's ladder (slope, tuning, self-oscillation, staying in
 * bounds) and LEAD's wavetables (level, aliasing) and filter types. */
#include <stdio.h>
#include <math.h>
#include "../engine/vs_engine.c"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)
#define N 44100
static double y[N];
static double at(double f)                          /* the level of one whole-Hz frequency in y */
{
    double c = 0, s = 0;
    for (int i = 0; i < N; ++i) { c += y[i] * cos(2 * M_PI * f * i / N); s += y[i] * sin(2 * M_PI * f * i / N); }
    return sqrt(c * c + s * s) * 2 / N;
}
static double db(double a) { return 20 * log10(a + 1e-9); }
static struct vs_voice v; static struct vs_coef c;
static double hz(int cut) { return 150 * pow(2, cut / 127.0 * 7.1); }
static double through(int ladder, int cut, double f, double amp)   /* gain at f, in dB */
{
    c.cut = cut << 16; c.f_amt = c.dk_cut = 0; v = (struct vs_voice){ .cut_now = cut << 16 }; zero32(ld_s, 4); ld_g = 0;
    f = floor(f);
    for (int i = 0; i < 2 * N; i += 30) {
        int32_t b[30];
        for (int k = 0; k < 30; ++k) b[k] = (int32_t)(amp * Q24 * sin(2 * M_PI * f * (i + k) / N));
        if (ladder) ladder_run(&v, &c, b, 30);
        else { struct vs_filt q = filt_of(&v, &c); filt_run(&q, &c, b, 30, &v.ic1, &v.ic2); }
        for (int k = 0; k < 30; ++k) if (i + k >= N) y[i + k - N] = b[k] / 16777216.0;
    }
    return db(at(f) / amp);
}
int main(void)
{
    vs_engine_init(); vs_engine_new_project(); vs_engine_apply_all();
    /* the ladder: 24 dB an octave, on pitch */
    c = coef[VS_BASS_T]; c.res_k = 0;
    double a = through(1, 60, hz(60), 0.02), b = through(1, 60, hz(60) * 4, 0.02), d = through(1, 60, hz(60) * 8, 0.02);
    printf("ladder: %.1f dB at the cutoff, %.1f two octaves up, %.1f three\n", a, b, d);
    CHECK(fabs(a + 12) < 1 && b - d > 22 && b - d < 34, "not a four-pole low-pass");
    c.res_k = 127 * 2200; c.cut = 60 << 16; v.cut_now = c.cut; zero32(ld_s, 4); ld_s[0] = Q24 / 8;
    double pk = 0, was = 0; int zc = 0;
    for (int i = 0; i < 2 * N; i += 30) {
        int32_t q[30] = { 0 }; ladder_run(&v, &c, q, 30);
        for (int k = 0; k < 30; ++k) if (i >= N) { double z = q[k] / 16777216.0; if (fabs(z) > pk) pk = fabs(z); zc += was < 0 && z >= 0; was = z; }
    }
    printf("RES full: sings at %d Hz (cutoff %.0f), level %.2f\n", zc, hz(60), pk);
    CHECK(pk > 0.05 && pk < 1 && fabs(zc / hz(60) - 1) < 0.02, "self-oscillation is off pitch or out of bounds");
    double worst = 0; uint32_t r = 1;                       /* everything at once: loud noise, a cutoff that jumps */
    for (int i = 0; i < 20000; ++i) {
        int32_t q[30]; if (i % 7 == 0) c.cut = (int)(white_s(&r) & 127) << 16;
        for (int k = 0; k < 30; ++k) q[k] = white_s(&r) * 3;
        ladder_run(&v, &c, q, 30);
        for (int k = 0; k < 30; ++k) if (fabs(q[k] / 16777216.0) > worst) worst = fabs(q[k] / 16777216.0);
    }
    printf("abused: %.2f at most\n", worst); CHECK(worst < 3, "the ladder runs away");
    /* the filter types, an octave and more either side of the cutoff */
    static const char want[VS_FTYPES][3] = { { 1, 1, 0 }, { 0, 1, 0 }, { 0, 1, 1 }, { 1, 0, 1 }, { 1, 2, 1 } };   /* 0 cut, 1 through, 2 up */
    for (int t = 0; t < VS_FTYPES; ++t) {
        double g[3]; vs_param_set(VS_LEAD_T, VS_RES, 90); vs_param_set(VS_LEAD_T, VS_DUCKCUT, t * 26 + 13);
        c = coef[VS_LEAD_T];
        for (int k = 0; k < 3; ++k) g[k] = through(0, 60, hz(60) * (k == 0 ? 0.1 : k == 1 ? 1 : 10), 0.05);
        printf("%-6s %6.1f %6.1f %6.1f dB below, at and above the cutoff\n", ftype_text[t], g[0], g[1], g[2]);
        for (int k = 0; k < 3; ++k) CHECK(want[t][k] == 0 ? g[k] < -12 : want[t][k] == 1 ? g[k] > -2 : g[k] > 6, "%s is not itself", ftype_text[t]);
    }
    /* the wavetables: equally loud, no numbers overrun, and nothing much between the harmonics on high notes */
    for (int t = 0; t < VS_TABLES; ++t) {
        wt_build(0, t);
        double alias = -200;
        for (int u = 0; u < VS_WAVES; ++u) {
            double e = 0; for (int i = 0; i < 128; ++i) e += (double)wt[0][u][i] * wt[0][u][i];
            e = sqrt(e / 128) / 16384;
            CHECK(e > 0.3 && e < 0.5, "%s wave %d has level %.2f", table_text[t], u + 1, e);
            for (int i = 0; i < WT_LEN; ++i) CHECK(iabs(wt[0][u][i]) < 32767, "%s wave %d clips", table_text[t], u + 1);
            if (u != 7) continue;
            for (int k = 0; k < 3; ++k) {
                const double f = k == 0 ? 220 : k == 1 ? 659 : 1319; uint32_t ph = 0, inc = (uint32_t)(f * 4294967296.0 / N + 0.5);
                for (int i = 0; i < N; i += 30) { zero32(xb, 30); wave_run(&ph, inc, WT_TOP, WT_TOP, Q24, 30); for (int q = 0; q < 30; ++q) y[i + q] = xb[q] / 16777216.0; }
                double all = 0, tones = 0; for (int i = 0; i < N; ++i) all += y[i] * y[i] * 2 / N;
                for (int h = 1; h * f < N / 2; ++h) { double z = at(h * f); tones += z * z; }
                double q = 10 * log10(fabs(all - tones) / tones + 1e-12); if (q > alias) alias = q;
            }
        }
        printf("%-6s: %.1f dB of what does not belong, at worst\n", table_text[t], alias);
        CHECK(alias < -34, "%s aliases", table_text[t]);
    }
    /* each step sits where its path says; a lock puts it elsewhere */
    vs_param_set(VS_LEAD_T, VS_SUB, 0); vs_param_set(VS_LEAD_T, VS_INDEX, 127); vs_param_set(VS_LEAD_T, VS_RATIO, 0);
    CHECK(vs_scan_step(0, 0) == 0 && vs_scan_step(0, 15) == 126 && vs_scan_step(0, 7) > 50 && vs_scan_step(0, 7) < 66, "RISE");
    st.pattern[0].steps[VS_LEAD_T][4] = VS_STEP_ON; vs_lock_set(0, 4, VS_LEAD_T, VS_SUB, 99);
    CHECK(vs_scan_step(0, 4) == 99 && vs_scan_step(0, 5) < 60, "a step's own place");
    vs_param_set(VS_LEAD_T, VS_FMDEC, 64); vs_param_set(VS_LEAD_T, VS_SUS, 127); vs_param_set(VS_LEAD_T, VS_GATE, 127);
    vs_transport(1);
    for (unsigned i = 0, done = 0; i < 4000 && !done; ++i) {
        int32_t o[128]; vs_locks_prepare(); vs_render(o, 64);
        if (pos_view[VS_LEAD_T] == 4 && countdown < 1500) { done = 1; printf("step 5 plays at %u of 127\n", vs_scan_now()); CHECK(vs_scan_now() >= 97 && vs_scan_now() <= 100, "the sound is where the screen says"); }
    }
    if (fails) return 1;
    puts("voices: all checks passed"); return 0;
}
