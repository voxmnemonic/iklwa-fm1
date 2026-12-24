/* Renders a stock project to a WAV: render_demo out.wav [project] [pattern, or 16: its song] [seconds] [mode]
 * mode: 0 all, 1..3 one track alone, 4 with a kick on channel 10 ducking it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/vs_engine.h"
#define B 128
static void w32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void w16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }
int main(int argc, char **argv)
{
    unsigned pj = argc > 2 ? (unsigned)atoi(argv[2]) : 0, q = argc > 3 ? (unsigned)atoi(argv[3]) : 0, sec = argc > 4 ? (unsigned)atoi(argv[4]) : 12, mode = argc > 5 ? (unsigned)atoi(argv[5]) : 0;
    vs_engine_init(); vs_engine_load_stock(pj); vs_engine_apply_all();
    if (q < VS_PATTERNS) vs_pattern_select(q); else vs_state()->song_on = 1;
    if (mode && mode < 4) vs_state()->mute = (uint8_t)(7u & ~(1u << (mode - 1)));
    vs_transport(1);
    unsigned n = sec * VS_SR / B;
    int32_t b[2 * B]; long peak = 0; double e = 0;
    FILE *f = fopen(argv[1], "wb"); if (!f) return 1;
    fwrite("RIFF", 4, 1, f); w32(f, 36 + n * B * 4); fwrite("WAVEfmt ", 8, 1, f); w32(f, 16); w16(f, 1); w16(f, 2);
    w32(f, VS_SR); w32(f, VS_SR * 4); w16(f, 4); w16(f, 16); fwrite("data", 4, 1, f); w32(f, n * B * 4);
    for (unsigned i = 0; i < n; ++i) {
        if (i % 8 == 0) { vs_locks_prepare(); }
        vs_lfo_tick(i * 1000u * B / VS_SR);
        if (mode == 4 && i % 230 == 0) vs_duck_hit(0, 110);
        if (i == n * 3 / 4) vs_transport(0);
        vs_render(b, B);
        for (int k = 0; k < 2 * B; ++k) { long a = labs((long)b[k]); if (a > peak) peak = a; e += (double)b[k] * b[k]; w16(f, (uint16_t)(int16_t)(b[k] >> 8)); }
    }
    fclose(f);
    printf("%.12s, pattern %u mode %u: peak %.3f rms %.4f\n", vs_stock_name(pj), q + 1, mode, peak / 8388608.0, __builtin_sqrt(e / (2.0 * n * B)) / 8388608.0);
    return 0;
}
