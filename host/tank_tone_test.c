/* Host test: how clean the TANK is around the NODE. It runs at half the sample
 * rate, so what is above 11 kHz must not fold back down into the tail, the tail
 * must not leave a mirror image of itself above 11 kHz, and a quiet tail must
 * not turn to grit. Sine in, CLEAN node; levels against the tone itself. */
#include <stdio.h>
#include <math.h>
#include "../engine/vs_engine.c"
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)
#define N 44100
static double y[N];
static void play(double f, double amp)              /* a second to settle, a second kept (left side) */
{
    vs_transport(0); vs_transport(0); silence_all();
    for (int i = 0; i < 2 * N; i += 30) {
        for (int k = 0; k < 30; ++k) {
            bus_vrb[k] = (int32_t)lrint(amp * 16777216.0 * sin(2 * M_PI * f * (i + k) / N)) | 1;
            bus_l[k] = bus_r[k] = 0;
        }
        tank_run(30, 0);
        for (int k = 0; k < 30; ++k) if (i + k >= N) y[i + k - N] = bus_l[k] / 16777216.0;
    }
}
static double at(double f)                          /* the level of one whole-Hz frequency in y */
{
    double c = 0, s = 0;
    for (int i = 0; i < N; ++i) { c += y[i] * cos(2 * M_PI * f * i / N); s += y[i] * sin(2 * M_PI * f * i / N); }
    return sqrt(c * c + s * s) * 2 / N;
}
static double db(double a, double b) { return 20 * log10((a + 1e-12) / b); }
int main(void)
{
    vs_engine_init(); vs_engine_new_project();
    vs_mparam_set(VS_M_NODE, 0); vs_mparam_set(VS_M_SINK, 64); vs_mparam_set(VS_M_WANDER, 0);
    vs_mparam_set(VS_M_DENSE, 90); vs_mparam_set(VS_M_REGEN, 50); vs_mparam_set(VS_M_TTONE, 64);
    /* the tank is a comb: average over a cluster of tones */
    double ref = 0;
    for (int k = 0; k < 8; ++k) { double f = 1500 + 137 * k; play(f, 0.1); double a = at(f); ref += a * a; }
    ref = sqrt(ref / 8);
    static const int hi[4] = { 13000, 15000, 17000, 20000 }; static const double most[4] = { -6, -18, -30, -45 };
    for (int j = 0; j < 4; ++j) {
        double e = 0;
        for (int k = 0; k < 8; ++k) { double f = hi[j] + 37 * k; play(f, 0.1); double a = at(22050 - f); e += a * a; }
        double d = db(sqrt(e / 8), ref); printf("%d Hz folds down to %d Hz at %.1f dB\n", hi[j], 22050 - hi[j], d);
        CHECK(d < most[j], "%d Hz folds back too loud", hi[j]);
    }
    static const int lo[3] = { 2000, 5000, 7000 }; static const double im[3] = { -45, -30, -18 };
    for (int j = 0; j < 3; ++j) {
        double e = 0, g = 0;
        for (int k = 0; k < 8; ++k) { double f = lo[j] + 37 * k, a, b; play(f, 0.1); a = at(f); b = at(22050 - f); g += a * a; e += b * b; }
        double d = db(sqrt(e), sqrt(g)); printf("%d Hz mirrored at %d Hz: %.1f dB\n", lo[j], 22050 - lo[j], d);
        CHECK(d < im[j], "%d Hz leaves a mirror image", lo[j]);
    }
    {   double t = 0, n = 0;                        /* a quiet tone: what is not the tone, against it */
        for (int k = 0; k < 8; ++k) {
            double f = 1500 + 137 * k; play(f, 0.01); double a = at(f), all = 0, m = 0;
            for (int i = 0; i < N; ++i) m += y[i] / N;
            for (int i = 0; i < N; ++i) all += (y[i] - m) * (y[i] - m) / N;
            t += a * a / 2; n += all - a * a / 2;
        }
        double d = 10 * log10(n / t); printf("grit under a -40 dB tone: %.1f dB\n", d);
        CHECK(d < -34, "quiet tails are gritty"); }
    if (fails) return 1;
    puts("tank tone: all checks passed"); return 0;
}
