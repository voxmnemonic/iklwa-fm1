/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * MIDI in, shared by the firmware (screen.c) and the browser build (web/).
 * Needs fm1_midi_send() and vs_engine.h. */
/* ---------------- MIDI (routing task) ----------------
 * What CUdGEL's link sends, and any other gear can too:
 *   clock, Start, Continue, Stop   the steps follow it (24 a beat; engine: clock_follow)
 *   Program Change 0-15            pattern 1-16, at the end of the bar while playing
 *   channel 10, notes 36-43        CUdGEL's tracks 1-8: they duck, they never play
 *   channel 10, CC 102-105         its SWARM RELAPSE RUPTURE POSSESSED, held: here
 *                                  BLOOM ENTOMB DROWN DESCENT
 *   channel 10, CC 106             whose line it is when the two characters talk
 *   channels 1-3, notes and bend   play BASS, LEAD, DRONE from a keyboard
 *   channel 10, CC 107             "is that IKLwA?": answered with CC 108, the same value
 * LINK switches the first three off one by one.
 * The SDK wants no audio edits and no sending in this callback, so TEMPO, which
 * works out the master sound again, and the answer are left for vs_midi_poll(). */
static uint8_t link_moves;
static volatile uint8_t link_ping;                        /* a question to answer: its value + 1, 0: none */
static void vs_midi_poll(void)                            /* control loop */
{
    unsigned q = vs_clock_tempo(), t = vs_state()->mparam[VS_M_TEMPO] * 16u;
    if (q > t + 11u || (q && q + 11u < t)) vs_mparam_set(VS_M_TEMPO, (int)((q + 8u) / 16u));   /* not on the edge of two */
    if (link_ping) { const uint8_t r[3] = { 0xb9, 108, (uint8_t)(link_ping - 1u) }; link_ping = 0; (void)fm1_midi_send(r, 3); }
}
void vs_device_midi(const uint8_t *m, size_t n)
{
    if (!m || !n) return;
    uint8_t status = m[0], link = vs_state()->link;
    if (status == 0xf8) {
        vs_link_alive();
        if (!(link & VS_LINK_CLOCK)) return;
        vs_clock_pulse();
        return;
    }
    if (status >= 0xfa && status <= 0xfc) {
        if (!(link & VS_LINK_CLOCK)) return;
        vs_transport(status != 0xfc);
        return;
    }
    unsigned type = status & 0xf0u, ch = status & 15u;
    if (type == 0xc0 && n >= 2) { if (link & VS_LINK_PATTERN) vs_pattern_select(m[1]); return; }
    if (n < 3) return;
    if (ch == 9) {
        if (type == 0x90 && m[2] && m[1] >= 36 && m[1] < 44) { vs_link_alive(); vs_duck_hit(m[1] - 36u, m[2]); }
        if (type == 0xb0 && m[1] == 107) link_ping = (uint8_t)(m[2] + 1u);
        if (type == 0xb0 && m[1] >= 102 && m[1] < 106) {
            unsigned bit = 1u << (m[1] - 102u);
            link_moves = (uint8_t)(m[2] >= 64 ? link_moves | bit : link_moves & ~bit);
            vs_link_alive(); vs_link_perf(link_moves);
        }
        if (type == 0xb0 && m[1] == 106) { vs_link_alive(); vs_link_cue(m[2]); }
    } else if (ch < VS_TRACKS && type == 0xe0) vs_midi_bend(ch, (m[2] << 7 | m[1]) - 8192);
    else if (ch < VS_TRACKS && (type == 0x90 || type == 0x80)) vs_midi_note(ch, m[1], type == 0x90 ? m[2] : 0);
}

