/* Host test: external MIDI clock, 24 pulses a beat. The steps follow it whatever
 * TEMPO says, evenly even when the pulses come in clumps as they do over
 * Bluetooth; swing still delays the odd steps; without pulses the internal
 * tempo takes over. The radio here is a model, not a measurement. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../engine/vs_engine.c"

#define BLOCK 128
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); ++fails; } } while (0)

static int32_t buf[2 * BLOCK];
static double now, sent, last_in;      /* samples; when the next pulse leaves; when the last one came */
static double step_at[4096], pulse_in[4096]; static int steps, pulses;
static double ble;                     /* connection interval, samples; 0: a cable */
static double lost = 0.05;             /* how often the radio has to repeat itself */
static double rnd(void) { return rand() / (RAND_MAX + 1.0); }

static double arrive(double t)         /* the sender's loop picks it up, the next radio event takes it */
{
    if (!ble) return t;
    t += rnd() * 5 * 44.1;
    double a = ceil(t / ble) * ble;
    while (rnd() < lost) a += ble;
    return a > last_in ? a : last_in;  /* in order */
}
static double next_in = -1;
static void run(double secs, double bpm)   /* bpm 0: no clock */
{
    double every = bpm ? 44100 * 60 / bpm / 24 : 0;
    for (double end = now + secs * 44100; now < end; now += BLOCK) {
        while (every) {
            if (next_in < 0) { if (sent < now - 44100) sent = now; next_in = arrive(sent); }
            if (next_in > now) break;
            vs_clock_pulse(); if (pulses < 4096) pulse_in[pulses] = next_in; ++pulses;
            last_in = next_in; next_in = -1; sent += every;
        }
        uint32_t t = run_request > 0 && !running ? 0 : tick; vs_render(buf, BLOCK);
        if (running && tick != t && steps < 4096) step_at[steps++] = now + BLOCK - (current_step_len - countdown);
    }
}
static void play(void) { steps = pulses = 0; next_in = -1; sent = now + rnd() * 600; vs_transport(1); }
/* how far steps a.. stray from an even grid at bpm: worst and rms, ms; and the grid's place */
static double worst, rms, mean;
static void even(const double *at, int a, int b, int by, double len)
{
    mean = 0; for (int i = a; i < b; ++i) mean += at[i * by] - i * len;
    mean /= b - a; worst = rms = 0;
    for (int i = a; i < b; ++i) { double e = fabs(at[i * by] - i * len - mean) / 44.1; rms += e * e; if (e > worst) worst = e; }
    rms = sqrt(rms / (b - a));
}

int main(void)
{
    vs_engine_init();
    vs_mparam_set(VS_M_SWING, 0); vs_mparam_set(VS_M_TEMPO, 90);

    play(); run(4, 0); even(step_at, 0, steps, 1, 7350);
    CHECK(steps >= 23 && steps <= 25 && worst < 0.1, "no clock: internal tempo (%d steps, %.2f ms)", steps, worst);
    vs_transport(0); run(1, 0);

    /* TEMPO stays at 90; a cable. Cold: the clock starts with PLAY, so the first step comes before it */
    static const double tempos[] = { 45, 90, 133, 200 };
    for (int cold = 0; cold < 2; ++cold) for (unsigned i = 0; i < 4; ++i) {
        double len = 44100 * 15 / tempos[i];
        if (!cold) run(3, tempos[i]);
        play(); run(20, tempos[i]);
        even(step_at, 0, steps, 1, len);
        CHECK(abs(steps - (int)(20 * 44100 / len)) <= 1 && worst < (cold ? 15 : 7), "cable, %g BPM: %d steps, off by %.2f ms", tempos[i], steps, worst);
        even(step_at, 16, steps, 1, len);
        CHECK(worst < 2, "cable, %g BPM, from bar 2: off by %.2f ms", tempos[i], worst);
        CHECK(abs((int)vs_clock_tempo() - (int)(16 * tempos[i])) <= 2, "tempo %g read as %g", tempos[i], vs_clock_tempo() / 16.0);
        vs_transport(0); run(1, 0);
    }

    /* Bluetooth: 7.5, 11.25 and 15 ms between radio events, 5% repeated */
    printf("              pulses as they come | steps as they play | first bar\n");
    for (int k = 0; k < 6; ++k) {
        ble = (k % 3 + 2) * 3.75 * 44.1; double bpm = k < 3 ? 90 : 140, len = 44100 * 15 / bpm, r;
        srand(7); run(4, bpm); play(); run(60, bpm);
        even(pulse_in, 0, pulses / 6, 6, len); r = worst;
        printf("%5.2f ms %3g BPM: worst %4.1f rms %3.1f ms", ble / 44.1, bpm, worst, rms);
        even(step_at, 16, steps, 1, len); double w = worst, q = rms, me = mean;
        printf(" | worst %4.1f rms %3.1f ms", w, q);
        even(step_at, 0, 16, 1, len); printf(" | worst %4.1f, off %4.1f, wobble %d\n", worst, (mean - me) / 44.1, vs_clock_wobble());
        CHECK(steps == pulses / 6 || abs(steps - pulses / 6) == 1, "Bluetooth: %d steps for %d pulses", steps, pulses);
        CHECK(w < 4 && w < r / 2, "Bluetooth: steps still uneven");
        CHECK(abs((int)vs_clock_tempo() - (int)(16 * bpm)) <= 6, "Bluetooth: tempo %g read as %g", bpm, vs_clock_tempo() / 16.0);
        vs_transport(0); run(1, 0);
    }
    /* the tempo changes under way: soon even again, and no step lost */
    srand(3); run(4, 100); play(); run(8, 100); run(12, 150);
    even(step_at, steps - 32, steps, 1, 4410);
    printf("100 to 150 BPM: %d steps, %d pulses, the last two bars off by %.1f ms\n", steps, pulses, worst);
    CHECK(worst < 4 && abs(steps - pulses / 6) <= 1, "tempo change");
    /* the radio goes quiet for 0.3 s, then everything comes at once */
    next_in = now + 0.3 * 44100; run(6, 150);
    even(step_at, steps - 24, steps, 1, 4410);
    printf("a 0.3 s gap: %d steps, %d pulses, then off by %.1f ms\n", steps, pulses, worst);
    CHECK(worst < 4 && abs(steps - pulses / 6) <= 1, "a gap");
    /* longer ones, and pulses that never come: the steps must end up where the sender's are */
    static const double gaps[] = { 0.1, 0.3, 0.6, 1, 2, 3, 5 }, at_bpm[] = { 90, 120, 174 };
    for (int lose = 0; lose < 2; ++lose) for (int b = 0; b < 3; ++b) for (unsigned g = 0; g < 7; ++g) {
        double every = 44100 * 2.5 / at_bpm[b], len = every * 6, gap = gaps[g] * 44100;
        ble = 11.25 * 44.1; vs_mparam_set(VS_M_TEMPO, (int)at_bpm[b]);   /* as vs_midi_poll does */
        run(4, at_bpm[b]); play(); double from = sent; run(8, at_bpm[b]);
        if (lose) { sent += every * (int)(gap / every); next_in = -1; } else next_in = now + gap;
        run(gaps[g] + 8, at_bpm[b]);
        double off = 0; for (int i = steps - 16; i < steps; ++i) off += (step_at[i] - from - i * len) / 44.1 / 16;
        CHECK(off > -5 && off < 30, "%g BPM, %g s %s: steps %.0f ms late", at_bpm[b], gaps[g], lose ? "lost" : "held up", off);
        vs_transport(0); run(1, 0);
    }
    /* TEMPO turned on the sender while it plays is no loss */
    for (int d = -1; d < 2; d += 2) {
        srand(9); run(4, 120); play(); for (int i = 0; i <= 40; ++i) run(0.2, 120 + d * i); run(8, 120 + d * 40);
        double len = 44100 * 15 / (120.0 + d * 40); int due = steps * 6;
        even(step_at, steps - 24, steps, 1, len);
        CHECK(worst < 4 && abs(due - pulses) <= 7, "TEMPO turned to %d: off by %.1f ms, %d pulses for %d", 120 + d * 40, worst, due, pulses);
        vs_transport(0); run(1, 0);
    }
    ble = 0; vs_mparam_set(VS_M_TEMPO, 90);

    /* swing: odd steps late by about a sixth of a step at swing 64 */
    vs_mparam_set(VS_M_SWING, 64); run(3, 90); play(); run(10, 90);
    double late = step_at[33] - step_at[32] - 7350;
    printf("swing: odd steps %.0f samples late\n", late);
    CHECK(late > 400 && late < 7350 / 2, "swing: odd steps late");
    vs_mparam_set(VS_M_SWING, 0);

    /* the clock stops without a Stop: internal tempo again after half a second */
    int before = steps; run(2, 0);
    printf("clock gone: %d more steps\n", steps - before);
    CHECK(steps - before >= 10 && steps - before <= 14, "clock gone: internal tempo takes over");
    /* and one that starts under a pattern already playing, with no Start */
    before = steps; run(8, 120);
    CHECK(abs(steps - before - 64) <= 3, "a clock with no Start: %d steps for 64", steps - before);

    if (fails) return 1;
    printf("midi clock: all checks passed\n");
    return 0;
}
