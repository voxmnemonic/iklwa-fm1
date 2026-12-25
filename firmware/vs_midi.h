/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * MIDI in, shared by the firmware (screen.c) and the browser build (web/).
 * Needs fm1_millis() and vs_engine.h. */
/* ---------------- MIDI (routing task) ----------------
 * What CUdGEL's link sends, and any other gear can too:
 *   clock, Start, Continue, Stop   the steps follow it (24 a beat, a step every 6)
 *   Program Change 0-15            pattern 1-16, at the end of the bar while playing
 *   channel 10, notes 36-43        CUdGEL's tracks 1-8: they duck, they never play
 *   channel 10, CC 102-105         its SWARM RELAPSE RUPTURE POSSESSED, held: here
 *                                  BLOOM ENTOMB DROWN DESCENT
 *   channel 10, CC 106             whose line it is when the two characters talk
 *   channels 1-3, notes and bend   play BASS, LEAD, DRONE from a keyboard
 * LINK switches the first three off one by one.
 * The SDK wants no audio edits in this callback, so TEMPO, which works out
 * the master sound again, is left for vs_midi_poll() in the control loop. */
static uint8_t clk_ph, clk_bpm;
static uint32_t clk_ms;
static uint8_t link_moves;
static volatile uint8_t clk_tempo;                        /* a TEMPO to set, 0: none */
static void vs_midi_poll(void)                            /* control loop */
{
    uint8_t b = clk_tempo;
    if (b) { clk_tempo = 0; vs_mparam_set(VS_M_TEMPO, b); }
}
void vs_device_midi(const uint8_t *m, size_t n)
{
    if (!m || !n) return;
    uint8_t status = m[0], link = vs_state()->link;
    if (status == 0xf8) {
        vs_link_alive();
        if (!(link & VS_LINK_CLOCK)) return;
        if (clk_ph % 6 == 0) vs_clock_step();
        if (++clk_ph == 24) {                             /* a beat: measure it */
            clk_ph = 0;
            uint32_t now = fm1_millis(), d = now - clk_ms;
            clk_ms = now;
            unsigned b = d ? (60000u + d / 2) / d : 0;
            if (b && b == clk_bpm && b != vs_state()->mparam[VS_M_TEMPO]) clk_tempo = (uint8_t)b;
            clk_bpm = (uint8_t)b;                         /* two beats agree before TEMPO moves */
        }
        return;
    }
    if (status >= 0xfa && status <= 0xfc) {
        if (!(link & VS_LINK_CLOCK)) return;
        if (status != 0xfc) clk_ph = 0;
        vs_transport(status != 0xfc);
        return;
    }
    unsigned type = status & 0xf0u, ch = status & 15u;
    if (type == 0xc0 && n >= 2) { if (link & VS_LINK_PATTERN) vs_pattern_select(m[1]); return; }
    if (n < 3) return;
    if (ch == 9) {
        if (type == 0x90 && m[2] && m[1] >= 36 && m[1] < 44) { vs_link_alive(); vs_duck_hit(m[1] - 36u, m[2]); }
        if (type == 0xb0 && m[1] >= 102 && m[1] < 106) {
            unsigned bit = 1u << (m[1] - 102u);
            link_moves = (uint8_t)(m[2] >= 64 ? link_moves | bit : link_moves & ~bit);
            vs_link_alive(); vs_link_perf(link_moves);
        }
        if (type == 0xb0 && m[1] == 106) { vs_link_alive(); vs_link_cue(m[2]); }
    } else if (ch < VS_TRACKS && type == 0xe0) vs_midi_bend(ch, (m[2] << 7 | m[1]) - 8192);
    else if (ch < VS_TRACKS && (type == 0x90 || type == 0x80)) vs_midi_note(ch, m[1], type == 0x90 ? m[2] : 0);
}

