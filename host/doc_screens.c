/* Screenshots for docs/HOW-TO-PLAY.md: drives the panel through each page of
 * the stock project (mostly its tenth pattern) and writes build/doc_<name>.rgba (240x240).
 * tools/doc_screens.sh turns them into docs/screens/<name>.png. */
#include <stdio.h>
#include <string.h>
#include "../engine/vs_engine.h"
#include "../ui/vs_ui.h"
#include "../ui/vs_gfx.h"

static const uint8_t white_keys[16] = { 0,2,4,6,7,9,11,12,14,16,18,19,21,23,24,26 };
static const uint8_t black_keys[11] = { 1,3,5,8,10,13,15,17,20,22,25 };
static uint32_t now;
static struct vs_input in;
static int32_t audio[256];

static int linked;
static void tick_ms(unsigned ms)
{
    for (unsigned t = 0; t < ms; t += 3) {
        if (linked) { vs_link_alive(); if (now / 3u % 222u == 0) vs_duck_hit(0, 118); }   /* CUdGEL's kick at 90 BPM */
        vs_render(audio, 128); now += 3;
        if (t % 33u == 0) vs_ui_draw(now);
    }
}
static void step(void) { vs_ui_update(&in, now); memset(in.enc, 0, sizeof in.enc); tick_ms(30); }
static void tap(int b) { in.buttons |= 1u << b; step(); in.buttons &= ~(1u << b); step(); }
static void key(uint8_t k) { in.keys |= 1u << k; step(); in.keys &= ~(1u << k); step(); }
static void hold_for(unsigned ms) { for (unsigned t = 0; t < ms; t += 30) step(); }   /* keep reading the panel */
static void knob(int k, int d) { in.enc[2 + k] = (int16_t)d; step(); }
static void shot(const char *name)
{
    vs_ui_draw(now);
    char path[128]; snprintf(path, sizeof path, "build/doc_%s.rgba", name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    uint8_t row[VS_W * 4];
    for (int y = 0; y < VS_H; ++y) { vs_gfx_row_rgba(y, row); fwrite(row, 1, sizeof row, f); }
    fclose(f);
}

static struct vs_state slot[VS_SLOTS]; static int used[VS_SLOTS];
static int f_save(void) { return 0; }
static int f_slot_save(unsigned i) { vs_state()->slot = (uint8_t)i; slot[i] = *vs_state(); used[i] = 1; return 0; }
static int f_slot_load(unsigned i) { if (!used[i]) return -1; *vs_state() = slot[i]; vs_engine_apply_all(); return 0; }
static int f_slot_erase(unsigned i) { used[i] = 0; return 0; }
static int f_slot_info(unsigned i, char name[13])
{
    if (!used[i]) { name[0] = 0; return 0; }
    memcpy(name, slot[i].name, 12); name[12] = 0; return 1;
}

int main(void)
{
    vs_engine_init();
    vs_engine_load_stock(); vs_pattern_select(9); vs_engine_apply_all();
    used[0] = 1; slot[0] = *vs_state(); memcpy(slot[0].name, "MY FIRST JAM", 12);
    struct vs_ui_hooks h = { f_save, f_slot_save, f_slot_load, f_slot_erase, f_slot_info };
    vs_ui_init(&h);
    in.knob = 600; in.battery = 630;
    step(); tick_ms(3000); shot("boot"); tick_ms(1700); shot("boot2");
    in.keys = 1; now = 9600; step(); in.keys = 0;            /* a key clears the words */
    linked = 1;

    tap(VS_B_PLAY); tick_ms(3000); shot("grid_bass");
    key(black_keys[1]); tick_ms(1200); shot("grid_lead");
    key(black_keys[2]); tick_ms(1200); shot("grid_drone");
    tap(VS_B_HOME); vs_pattern_select(10); memset(vs_state()->punch, 0, sizeof vs_state()->punch); in.buttons = 0; tap(VS_B_SEQ); tick_ms(3500);
    in.keys |= 1u << white_keys[8]; step(); in.enc[0] = -1; step(); key(black_keys[3]); tick_ms(100); shot("step");
    in.keys &= ~(1u << white_keys[8]); step();
    key(black_keys[0]); in.keys |= 1u << white_keys[3]; step(); knob(1, 6); tick_ms(100); shot("lock"); in.keys &= ~(1u << white_keys[3]); step(); tick_ms(1500);
    key(black_keys[2]); tap(VS_B_ENV); tick_ms(700); shot("stack");
    tap(VS_B_ENV); tick_ms(300); shot("drone_fm"); tap(VS_B_ENV); tick_ms(700); shot("motion");
    key(black_keys[1]); tap(VS_B_OCT_DOWN); tap(VS_B_OCT_DOWN); tick_ms(1900); shot("table");
    in.keys |= 1u << white_keys[6]; step(); knob(2, 6); hold_for(200); shot("table_step"); in.keys = 0; step();
    tap(VS_B_ENV); knob(1, 1); tick_ms(1500); shot("scan");
    tap(VS_B_ENV); tick_ms(700); shot("lead_osc2");
    tap(VS_B_ENV); knob(3, 1); tick_ms(700); shot("lead_filter"); knob(3, -1);
    key(black_keys[0]); tick_ms(300); shot("bass_filter"); tap(VS_B_OCT_DOWN); tick_ms(300); shot("osc3");
    tap(VS_B_OCT_DOWN); tap(VS_B_OCT_DOWN); tick_ms(300); shot("osc1");
    key(black_keys[1]); tap(VS_B_OCT_DOWN); tap(VS_B_OCT_DOWN); tap(VS_B_OCT_DOWN); knob(0, 1); tick_ms(700); shot("dirt");
    tap(VS_B_FX); knob(1, 1); tick_ms(900); shot("chorus");
    tap(VS_B_FX); knob(1, 1); tick_ms(900); shot("tank");
    tap(VS_B_FX); knob(0, 30); knob(0, 10); tick_ms(900); shot("node");
    tap(VS_B_FX); tick_ms(900); shot("duck"); tap(VS_B_FX); tick_ms(900); shot("output");
    tap(VS_B_GLO); tick_ms(700); shot("global"); tap(VS_B_GLO); knob(1, 1); tick_ms(700); shot("link");
    tap(VS_B_HOME); while (now % 11000u > 1000u) tick_ms(90); vs_link_cue(3); tick_ms(900); shot("talk"); tap(VS_B_GLO); tap(VS_B_GLO); tick_ms(15000);   /* her line */
    linked = 0; tick_ms(2600); shot("alone"); linked = 1;
    tap(VS_B_GLO); tick_ms(700); shot("song");
    tap(VS_B_LFO); for (int i = 0; i < 12; ++i) knob(0, 1); knob(1, 1); knob(2, 40); tick_ms(700); shot("lfo"); knob(2, -40); for (int i = 0; i < 12; ++i) knob(0, -1); tap(VS_B_ARP); knob(0, 1); knob(0, 1); knob(0, 1); tick_ms(700); shot("mixer");
    tap(VS_B_SCL); key(white_keys[2]); tick_ms(900); shot("corrupt"); key(white_keys[2]);
    tap(VS_B_SCL); tap(VS_B_EDIT); key(black_keys[2]); tick_ms(900); shot("keys"); tap(VS_B_EDIT); tap(VS_B_EDIT);
    tap(VS_B_SAVE); for (int i = 0; i < 15; ++i) knob(0, 1); tick_ms(1500); shot("files");
    tap(VS_B_SEQ); key(black_keys[1]);
    in.keys |= 1u << black_keys[8]; hold_for(900); shot("bloom"); in.keys = 0; step(); tick_ms(1200);
    in.keys |= 1u << black_keys[9]; hold_for(900); hold_for(300); shot("entomb"); in.keys = 0; step(); tick_ms(1200);
    in.keys |= 1u << black_keys[10]; hold_for(1500); shot("drown"); in.keys = 0; step(); tick_ms(1500);
    in.buttons |= 1u << VS_B_LFO; hold_for(1200); shot("descent"); in.buttons = 0; step(); tick_ms(600);
    tap(VS_B_HOME); in.keys |= 1u << black_keys[10]; hold_for(1500); shot("home_drown"); in.keys = 0; step(); knob(1, 1); tick_ms(100); shot("home_knob"); tick_ms(1500);
    tap(VS_B_SEQ); knob(1, 1); tick_ms(100); shot("grid_knob"); tick_ms(2600);
    tap(VS_B_SEQ); key(black_keys[8]); for (int s = 12; s < 16; ++s) key(white_keys[s]);
    key(black_keys[9]); key(white_keys[7]); key(white_keys[15]); key(black_keys[10]); key(white_keys[4]); tick_ms(900); shot("punch");
    tap(VS_B_SEQ); key(black_keys[1]); for (int i = 12; i < 14; ++i) key(white_keys[i]); knob(0, -1); key(white_keys[6]); knob(1, 0); in.buttons |= 1u << VS_B_OCT_UP; hold_for(500); tick_ms(1500); shot("bend");
    in.buttons = 0; step(); tap(VS_B_SEQ); in.keys |= 1u << white_keys[4]; step(); tap(VS_B_OCT_UP); shot("bend_step"); in.keys = 0; step();
    memset(vs_state()->punch, 0, sizeof vs_state()->punch); tap(VS_B_HOME); key(black_keys[0]); knob(1, 30); vs_mparam_set(VS_M_TDRIVE, 40); tick_ms(3300); while (now % 11000u > 8000u || now % 4500u < 600u) tick_ms(90);
    shot("home"); key(black_keys[1]); knob(3, 1); knob(3, 1); knob(0, -9); shot("home_filter"); tick_ms(2600);
    for (int i = 0; i < 4; ++i) { while (now % 11000u < 10000u) tick_ms(90); char n[12]; snprintf(n, sizeof n, "face%d", (int)((now / 11000u * 7u + 1u) % 4u)); shot(n); tick_ms(1200); }
    vs_mparam_set(VS_M_TDRIVE, 127); vs_mparam_set(VS_M_REGEN, 127); vs_mparam_set(VS_M_SINK, 0); hold_for(2700); while (now % 11000u > 3000u) tick_ms(90); shot("rage");
    tap(VS_B_SEQ); tap(VS_B_PLAY); tick_ms(3000); shot("stopped");
    tap(VS_B_SAVE); key(black_keys[1]); for (int i = 0; i < 3; ++i) knob(0, 1);
    key(white_keys[0]); tick_ms(1600); shot("sounds");
    vs_ui_init(&h); tick_ms(8000); shot("intro_a"); tick_ms(3500); shot("intro");
    puts("doc screens written");
    return 0;
}
