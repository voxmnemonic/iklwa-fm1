/* Host test: external MIDI clock. With grid pulses (every 6th MIDI clock)
 * arriving, each step waits for its pulse, whatever TEMPO says; swing still
 * delays the odd steps; without pulses the internal tempo takes over. */
#include <stdio.h>
#include "../engine/vs_engine.h"

#define BLOCK 64
static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); ++fails; } } while (0)

static int32_t buf[2 * BLOCK];
static unsigned last_pos;
static long now;                       /* samples since PLAY */
static long step_at[64]; static int steps;
static void block(void)
{
    vs_render(buf, BLOCK); now += BLOCK;
    unsigned p = vs_track_position(0);
    if (p != last_pos) { if (steps < 64) step_at[steps] = now - BLOCK; ++steps; last_pos = p; }
}
/* run with a grid pulse every `every` samples (0: none) for `pulses` pulses */
static void run(long every, int pulses)
{
    for (int k = 0; k < pulses; ++k) {
        if (every) vs_clock_step();
        for (long s = 0; s < (every ? every : 7350); s += BLOCK) block();
    }
}
static void start(void)
{
    vs_transport(0); for (int i = 0; i < 40; ++i) block();
    steps = 0; last_pos = 0xff; now = 0;
    vs_transport(1);
}

int main(void)
{
    vs_engine_init();
    vs_mparam_set(VS_M_SWING, 0); vs_mparam_set(VS_M_TEMPO, 90);

    /* internal tempo: 90 BPM, a step every 7350 samples */
    start(); run(0, 12);
    CHECK(steps >= 11 && steps <= 13, "no clock: internal tempo runs");

    /* the clock is slower than TEMPO: one step a pulse, never ahead */
    vs_clock_step(); for (int i = 0; i < 10; ++i) block();   /* clock seen */
    start(); run(12000, 16);
    printf("slow clock: %d steps for 16 pulses\n", steps);
    CHECK(steps == 16, "slow clock: one step per pulse");
    int on_time = 1;
    for (int k = 0; k < 16; ++k) if (step_at[k] / 12000 != k) on_time = 0;
    CHECK(on_time, "slow clock: each step in its own pulse's window");

    /* faster than TEMPO: still one step a pulse */
    start(); run(3000, 24);
    printf("fast clock: %d steps for 24 pulses\n", steps);
    CHECK(steps == 24, "fast clock: one step per pulse");

    /* swing: odd steps late by about a sixth of a step at swing 64 */
    vs_mparam_set(VS_M_SWING, 64);
    start(); run(8000, 8);
    long late = step_at[1] - 8000, early = step_at[2] - 16000;
    printf("swing: odd step %ld samples after its pulse, even %ld\n", late, early);
    CHECK(early >= 0 && early < 2 * BLOCK, "swing: even steps on the pulse");
    CHECK(late > 400 && late < 8000 / 2, "swing: odd steps late");
    vs_mparam_set(VS_M_SWING, 0);

    /* the clock stops without a Stop: internal tempo again after half a second */
    start(); run(8000, 4);
    int before = steps;
    run(0, 8);
    printf("clock gone: %d more steps\n", steps - before);
    CHECK(steps - before >= 4, "clock gone: internal tempo takes over");

    if (fails) return 1;
    printf("midi clock: all checks passed\n");
    return 0;
}
