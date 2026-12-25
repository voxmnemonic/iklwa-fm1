/* Host test: the stock projects and built-in sounds, bit for bit. A change
 * that is not meant to be heard must leave these sums alone; one that is prints
 * the new ones to paste here. */
#include <stdio.h>
#include "../engine/vs_engine.c"
static const uint32_t want[VS_STOCKS + VS_TRACKS] = { 0xbacd1e39u, 0xda53734fu, 0xd72a4402u, 0x19807f77u, 0xe4c7f5c1u, 0x2144c112u, 0xd504bff8u };
static uint32_t h, now; static int32_t b[256];
static void run(int blocks)
{
    while (blocks--) {
        vs_locks_prepare(); vs_lfo_tick(now += 3); vs_render(b, 128);
        for (int k = 0; k < 256; ++k) h = (h ^ (uint32_t)b[k]) * 16777619u;
    }
}
static int fails;
static void check(unsigned i, const char *name)
{
    printf("%.12s: 0x%08xu%s\n", name, h, h == want[i] ? "" : "  <- FAIL: it sounds different");
    fails += h != want[i];
}
static void project(unsigned s, unsigned i)
{
    h = 2166136261u; vs_engine_load_stock(s); vs_engine_apply_all();
    for (unsigned q = 0; q < st.song_len; ++q) {
        vs_pattern_select(q); vs_transport(1); run(1400);
        vs_perf(1u << (q & 3u)); run(300); vs_perf(0); vs_transport(0); run(200);
    }
    check(i, vs_stock_name(s));
}
int main(void)
{
    vs_engine_init();
    for (unsigned s = 1; s < VS_STOCKS; ++s) project(s, s - 1u);
    for (unsigned t = 0; t < VS_TRACKS; ++t) {
        h = 2166136261u;
        for (unsigned i = 0; i < VS_BUILTIN; ++i) {
            struct vs_sound s; vs_engine_new_project(); vs_sound_builtin(t, i, &s); vs_sound_set(t, &s); vs_engine_apply_all();
            for (unsigned k = 0; k < 16; k += 4) { st.pattern[0].steps[t][k] = (uint8_t)(VS_STEP_ON | k << 4); st.pattern[0].ext[t][k] = 2; }
            vs_transport(1); run(500); vs_transport(0); run(150);
        }
        check(VS_STOCKS - 1u + t, vs_track_name(t));
    }
    project(0, VS_STOCKS - 1u + VS_TRACKS);                 /* last: what came before leaves the oscillators where they are */
    if (fails) return 1;
    puts("golden: every sound as it was"); return 0;
}
