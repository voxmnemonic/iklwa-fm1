/* Host test: She Who Weeps talking with CUdGEL's Magic Maker, through the real
 * MIDI code: her lines on her cues, listening on his, and alone as before. */
#include <stdio.h>
#include <string.h>
#include "../ui/vs_ui.c"
static uint32_t now = 1;
static int fm1_midi_send(const uint8_t *m, size_t n) { (void)m; (void)n; return 0; }
#include "../firmware/vs_midi.h"

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); ++fails; } } while (0)
static struct vs_input in; static int32_t pcm[256];
static void ms(int n)
{
    static unsigned f;
    for (int e = (int)now + n; (int)now < e; now += 3) {
        vs_midi_poll(); vs_ui_update(&in, now); vs_render(pcm, 128);
        if (now / 90u != f) { f = now / 90u; vs_ui_draw(now); }
    }
}
static void cue(int v) { vs_device_midi((const uint8_t[]){ 0xb9, 106, (uint8_t)v }, 3); ms(100); }
static void clocks(int n) { while (n--) { vs_device_midi((const uint8_t[]){ 0xf8 }, 1); ms(21); } }
static void tap(int b) { in.buttons = 1u << b; ms(30); in.buttons = 0; ms(30); }

int main(void)
{
    int sp;
    vs_engine_init(); vs_ui_init(&(struct vs_ui_hooks){ 0 });
    ms(14100); tap(VS_B_HOME); clocks(100);
    CHECK(vs_linked() && !her_talk(now) && home_line(now) != 0, "a clock alone, or an older CUdGEL: her own lines");
    cue(0); CHECK(vs_linked() && listening(now) && !strcmp(home_line(now), "..."), "his line: she listens");
    cue(1); CHECK(home_line(now) == talk_lines[0] && she_says(now, &sp) == talk_lines[0], "her cue: her answer, on every page");
    cue(1); CHECK(home_line(now) == talk_lines[0], "the same cue twice does no harm");
    ms(9000); CHECK(home_line(now) == talk_lines[0], "one lost cue: she waits");
    ms(2000); CHECK(!strcmp(home_line(now), "HE IS GONE. SHE SINGS ANYWAY."), "the cable is out");
    ms(6000); CHECK(!her_talk(now), "then her own lines");
    cue(3); clocks(520); CHECK(!strcmp(her_talk(now), "HE IS SLEEPING. SING SOFTLY."), "clock but no cues: he sleeps");
    cue(3); CHECK(home_line(now) == talk_lines[1], "and is back at once");
    ui.saved_at = now; CHECK(!strcmp(home_line(now), "IT WILL REMEMBER."), "a save still comes first"); ui.saved_at = 0;
    cue(127); CHECK(!her_talk(now), "a line she doesn't know: no talk");
    for (int v = 0; v < 128; ++v) for (int view = VIEW_SEQ; view <= VIEW_BEND; ++view) { ui.view = view; cue(v); }   /* every page, under ASan */
    for (unsigned i = 0; i < N_TALK; ++i) CHECK(slen(talk_lines[i]) <= 38, "a line fits its row");
    if (fails) return 1;
    printf("talk: all checks passed\n");
    return 0;
}
