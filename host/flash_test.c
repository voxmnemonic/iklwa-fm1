/* Host test: firmware/screen.c storage against a simulated user partition.
 * Built with FM1_HOST_TEST and the fm1_open headers. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "fm1.h"
#include "instrument.h"
#include "velvet/vs_engine.h"

static uint8_t part[536576];
static int fail_after = -1;     /* simulate power loss: fail the Nth write */
static int writes;
uint32_t fm1_flash_size(void) { return sizeof part; }
int fm1_flash_read(uint32_t o, void *d, size_t n) { if (o + n > sizeof part) return -1; memcpy(d, part + o, n); return 0; }
int fm1_flash_erase(uint32_t o) { if (o % 4096) return -1; memset(part + o, 0xff, 4096); return 0; }
int fm1_flash_write(uint32_t o, const void *d, size_t n)
{
    if (fail_after >= 0 && writes++ >= fail_after) return -2;
    const uint8_t *s = d;
    for (size_t i = 0; i < n; ++i) { if ((part[o + i] & s[i]) != s[i]) return -4; part[o + i] &= s[i]; }
    return 0;
}
/* panel/LCD stubs */
void fm1_controls_init(void) {}
void fm1_controls_read(struct fm1_controls *c) { memset(c, 0, sizeof *c); }
void fm1_led_set(unsigned k, int on) { (void)k; (void)on; }
void fm1_screen_init(void) {}
int fm1_screen_pending(void);
void fm1_screen_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
int fm1_screen_pending(void) { return 0; }
int fm1_screen_submit(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t *p, size_t c) { (void)x;(void)y;(void)w;(void)h;(void)p;(void)c; return 0; }
static uint32_t host_ms;
uint32_t fm1_millis(void) { return host_ms += 50; }
void fm1_audio_stats_read(struct fm1_audio_stats *s) { memset(s, 0, sizeof *s); }
static uint8_t said[3]; static int sent;
int fm1_midi_send(const uint8_t *m, size_t n) { memcpy(said, m, n < 3 ? n : 3); ++sent; return 0; }
/* Bluetooth API: only referenced (SDK link contract), never called here */
int fm1_ble_set_role(enum fm1_ble_role r) { (void)r; return 0; }
int fm1_ble_scan(void) { return 0; }
int fm1_ble_connect(unsigned i) { (void)i; return 0; }
int fm1_ble_disconnect(void) { return 0; }
int fm1_ble_forget_bonds(void) { return 0; }
void fm1_ble_get_status(struct fm1_ble_status *s) { memset(s, 0, sizeof *s); }
int fm1_ble_get_device(unsigned i, struct fm1_ble_device *d) { (void)i; memset(d, 0, sizeof *d); return -1; }
int fm1_bluetooth_configure(unsigned f) { (void)f; return 0; }
int groove_master_update(unsigned adc) { (void)adc; return 0; }
unsigned fm1_engine_output_level(void) { return 100; }
void fm1_bluetooth_get_status(struct fm1_bluetooth_status *s) { memset(s, 0, sizeof *s); }

/* the functions under test, plus the UI hook that calls save */
#include "../firmware/screen.c"

#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); return 1; } } while (0)

int main(void)
{
    memset(part, 0xff, sizeof part);
    groove_screen_init();                                  /* blank flash: defaults */
    CHECK(vs_state()->param[0][VS_TUNE] == 36, "defaults on blank flash");
    vs_param_set(0, VS_TUNE, 77); vs_state()->pattern[3].steps[2][40] = 3;
    CHECK(storage_save() == 0, "save 1");
    vs_param_set(0, VS_TUNE, 88);
    CHECK(storage_save() == 0, "save 2 (other slot)");
    vs_engine_load_stock(0);
    storage_load();
    CHECK(vs_state()->param[0][VS_TUNE] == 88, "newest slot wins");
    CHECK(vs_state()->pattern[3].steps[2][40] == 3, "pattern data round-trips");
    /* corrupt the newer slot's payload: CRC must reject it, older (77) loads */
    uint32_t newer = (save_sequence & 1u);
    uint8_t saved_byte = part[VS_FLASH_BASE + newer * VS_SLOT_BYTES + 100];
    part[VS_FLASH_BASE + newer * VS_SLOT_BYTES + 100] ^= 0x5a;
    vs_engine_load_stock(0); storage_load();
    CHECK(vs_state()->param[0][VS_TUNE] == 77, "corrupt slot rejected, older slot used");
    part[VS_FLASH_BASE + newer * VS_SLOT_BYTES + 100] = saved_byte;
    vs_engine_load_stock(0); storage_load();
    CHECK(vs_state()->param[0][VS_TUNE] == 88, "repaired slot is newest again");
    /* power cut during save 3: the newest complete save (88) must survive */
    vs_param_set(0, VS_TUNE, 99);
    for (int cut = 0; cut < 3; ++cut) {
        fail_after = cut; writes = 0;
        CHECK(storage_save() != 0, "interrupted save reports failure");
        fail_after = -1;
        vs_engine_load_stock(0); storage_load();
        CHECK(vs_state()->param[0][VS_TUNE] == 88, "previous save survives an interrupted write");
        vs_param_set(0, VS_TUNE, 99);
    }
    CHECK(storage_save() == 0, "save after recovery");
    vs_engine_load_stock(0); storage_load();
    CHECK(vs_state()->param[0][VS_TUNE] == 99, "new save loads");
    /* project slots: save two projects, load them back, clear one */
    struct vs_state *st = vs_state();
    vs_param_set(0, VS_TUNE, 11); memcpy(st->name, "INDUSTRY ONE", 12);
    CHECK(project_save(3) == 0, "project save slot 4");
    vs_param_set(0, VS_TUNE, 33); memcpy(st->name, "RUST TWO    ", 12);
    CHECK(project_save(9) == 0, "project save slot 10");
    char nm[13];
    CHECK(project_info(3, nm) == 1 && strcmp(nm, "INDUSTRY ONE") == 0, "slot info name");
    CHECK(project_info(9, nm) == 1 && strcmp(nm, "RUST TWO") == 0, "slot info trimmed name");
    CHECK(project_info(0, nm) == 0, "empty slot reports empty");
    CHECK(project_load(3) == 0 && st->param[0][VS_TUNE] == 11 && st->slot == 3, "load slot 4");
    CHECK(project_load(9) == 0 && st->param[0][VS_TUNE] == 33 && st->slot == 9, "load slot 10");
    vs_engine_load_stock(0); storage_load();
    CHECK(st->param[0][VS_TUNE] == 33 && st->slot == 9, "boot restores the last loaded project");
    CHECK(project_erase(3) == 0 && project_info(3, nm) == 0, "clear slot");
    CHECK(project_load(3) != 0, "cleared slot will not load");
    CHECK(project_info(9, nm) == 1, "other slot untouched");
    /* locks, note lengths, stacks and a song round-trip */
    vs_lock_clear(2, 0xff, 0); vs_lock_clear(2, 0xff, 1); vs_lock_clear(2, 0xff, 2);
    CHECK(vs_lock_set(2, 5, 0, VS_DRIVE, 120) == 0 && vs_lock_set(2, 5, 0, VS_DTYPE, 40) == 0, "set locks");
    st->pattern[2].ext[2][7] = 5u << 5 | 12u; st->link = 5;
    st->song[0].pattern = 4; st->song[0].bars = 3; st->song_len = 1; st->song_on = 1;
    CHECK(project_save(8) == 0, "save with locks and lengths");
    vs_engine_new_project(); vs_engine_apply_all();
    CHECK(project_load(8) == 0 && vs_lock_get(2, 5, 0, VS_DRIVE) == 120 && st->pattern[2].ext[2][7] == (5u << 5 | 12u)
          && st->link == 5 && st->song_len == 1 && st->song[0].bars == 3, "they come back");
    for (int i = 0; i < VS_LOCKS - 2; ++i) vs_lock_set(2, (unsigned)(10 + i), 1, VS_DRIVE, i);
    CHECK(vs_lock_set(2, 60, 1, VS_DRIVE, 1) == -1, "pool full reported");
    {   /* a CUdGEL save in the slot is not taken for one of ours */
        struct vs_header hc = { 0x50564c56u, 12u, 0, 9971u, 0 };
        uint32_t at = VS_PROJ_BASE + 5u * VS_SLOT_BYTES;
        memset(part + at, 0xff, VS_SLOT_BYTES); memcpy(part + at, &hc, sizeof hc);
        CHECK(project_info(5, nm) == 0 && project_load(5) != 0, "CUdGEL's save is refused");
    }
    {   /* a version 1 save, from before BASS and LEAD got their new voices */
        vs_engine_new_project();
        for (unsigned t = 0; t < 3; ++t) for (unsigned p = 0; p < VS_NPARAM; ++p) st->param[t][p] = (uint8_t)(t * 40 + p);
        st->pattern[1].steps[1][4] = 0x31;
        st->lock[0][0] = (struct vs_lock){ 3, 2, 21, 99 };          /* DRONE's MOTION DEPTH, as it was numbered then */
        st->lock[0][1] = (struct vs_lock){ 4, 0, 5, 99 };           /* BASS's FM INDEX: gone */
        st->lock[0][2] = (struct vs_lock){ 5, 1, 8, 99 };           /* LEAD's CUTOFF */
        st->lfo[1][0][0] = 9;                                       /* on LEAD's CUTOFF */
        CHECK(project_save(6) == 0, "save as version 1");
        uint8_t *rec = part + VS_PROJ_BASE + 6u * VS_SLOT_BYTES; struct vs_header h1;      /* it ended before the bends */
        memcpy(&h1, rec, sizeof h1); h1.version = 1; h1.size = offsetof(struct vs_state, bend);
        h1.crc = vs_crc32(rec + sizeof h1, h1.size); memcpy(rec, &h1, sizeof h1);
        memset(rec + sizeof h1 + h1.size, 0xff, sizeof(struct vs_state) - h1.size);
        vs_engine_new_project();
        CHECK(project_load(6) == 0 && st->pattern[1].steps[1][4] == 0x31, "a version 1 project loads");
        CHECK(st->param[2][VS_X2] == 80 + 21 && st->param[2][VS_CUT] == 80 + 8 && st->param[2][VS_REL] == 80 + 19, "DRONE sounds as it did");
        CHECK(st->param[0][VS_TUNE] == 1 && st->param[0][VS_REL] == 19 && st->param[0][VS_WAVE] == 53, "BASS keeps its tune and envelope, on the new oscillators");
        CHECK(vs_lock_get(0, 3, 2, VS_X2) == 99 && vs_lock_get(0, 5, 1, VS_CUT) == 99 && vs_lock_count(0) == 2, "locks follow their settings");
        CHECK(st->lfo[1][0][0] == VS_CUT + 1, "so do LFOs");
        CHECK(st->bend[0][0] == 12 && st->bend[1][1] == 28, "and the bends start as shipped");
        vs_engine_load_stock(0); vs_engine_apply_all();
    }
    {   /* every pattern's sound is saved; a version 2 project had one, and every pattern gets it */
        vs_engine_new_project(); vs_engine_apply_all();
        vs_param_set(0, VS_CUT, 21); st->kit[5].param[0][VS_CUT] = 55; st->kit[5].fx[VS_M_REGEN] = 7; st->kit[15].bend[2][0] = 9;
        CHECK(project_save(6) == 0, "save with two sounds"); vs_engine_new_project(); vs_engine_apply_all();
        CHECK(project_load(6) == 0 && st->param[0][VS_CUT] == 21 && st->kit[5].param[0][VS_CUT] == 55 && st->kit[5].fx[VS_M_REGEN] == 7 && st->kit[15].bend[2][0] == 9, "each pattern's sound comes back");
        uint8_t *rec = part + VS_PROJ_BASE + 6u * VS_SLOT_BYTES; struct vs_header h2;
        memcpy(&h2, rec, sizeof h2); h2.version = 2; h2.size = offsetof(struct vs_state, kit);
        h2.crc = vs_crc32(rec + sizeof h2, h2.size); memcpy(rec, &h2, sizeof h2);
        memset(rec + sizeof h2 + h2.size, 0xff, sizeof(struct vs_state) - h2.size);
        CHECK(h2.size == 7621, "a version 2 save is as long as it was");
        CHECK(project_info(6, nm) == 1 && project_load(6) == 0, "a version 2 project loads");
        for (unsigned q = 0; q < VS_PATTERNS; ++q) CHECK(st->kit[q].param[0][VS_CUT] == 21 && st->kit[q].bend[1][0] == 12 && !memcmp(st->kit[q].fx, st->mparam, VS_NFX), "every pattern has its sound");
        vs_engine_load_stock(0); vs_engine_apply_all();
    }
    {   /* the tracks' own sounds: last slot of the last track too, a cut save, and nothing else touched */
        struct vs_sound a = { .name = "MY OWN BASS " }, b; static uint8_t before[sizeof part];
        vs_param_set(0, VS_CUT, 17); vs_sound_get(0, &a);
        memcpy(before, part, sizeof part);
        CHECK(sound_store(0, &b, VS_SND_READ) != 0, "no sound yet");
        CHECK(sound_store(0, &a, VS_SND_WRITE) == 0 && sound_store(47, &a, VS_SND_WRITE) == 0 && sound_store(48, &a, VS_SND_WRITE) != 0, "sounds save");
        CHECK(sound_store(47, &b, VS_SND_READ) == 0 && !memcmp(&a, &b, sizeof a), "and come back whole");
        CHECK(!memcmp(before, part, VS_SND_BASE) && !memcmp(before + GROOVE_LIBRARY_OFFSET, part + GROOVE_LIBRARY_OFFSET, sizeof part - GROOVE_LIBRARY_OFFSET), "projects untouched");
        for (int cut = 0; cut < 2; ++cut) {
            fail_after = cut; writes = 0; CHECK(sound_store(0, &a, VS_SND_WRITE) != 0, "a cut save says so"); fail_after = -1;
            CHECK(sound_store(0, &b, VS_SND_READ) != 0 && sound_store(47, &b, VS_SND_READ) == 0, "its slot is empty, the others stay");
        }
        part[VS_SND_BASE + 47 * 4096 + 40] ^= 1; CHECK(sound_store(47, &b, VS_SND_READ) != 0, "a damaged sound is refused");
        CHECK(sound_store(47, &a, VS_SND_WRITE) == 0 && sound_store(47, &a, VS_SND_ERASE) == 0 && sound_store(47, &b, VS_SND_READ) != 0, "clear");
        CHECK(project_info(8, nm) == 1, "projects still there");
    }
    st->song_on = 0; st->link = 7;
    /* MIDI routing */
    vs_device_midi((const uint8_t[]){0xfa}, 1);
    int32_t buf[256]; vs_render(buf, 128);
    CHECK(vs_running(), "MIDI start runs transport");
    vs_device_midi((const uint8_t[]){0xfc}, 1); vs_render(buf, 128);
    CHECK(!vs_running(), "MIDI stop");
    /* MIDI clock at 133 BPM (a pulse every 829 samples): TEMPO follows, from the control loop only */
    vs_mparam_set(VS_M_TEMPO, 90);
    for (unsigned at = 0, due = 0; at < 90 * 829; at += 128) {
        for (; due <= at; due += 829) vs_device_midi((const uint8_t[]){0xf8}, 1);
        vs_render(buf, 128);
    }
    CHECK(st->mparam[VS_M_TEMPO] == 90, "but not from the MIDI task");
    vs_midi_poll();
    CHECK(st->mparam[VS_M_TEMPO] == 133, "MIDI clock sets TEMPO");
    vs_device_midi((const uint8_t[]){0xb9, 107, 5}, 3); CHECK(!sent, "no answer from the MIDI task");
    vs_midi_poll(); vs_midi_poll(); CHECK(sent == 1 && said[0] == 0xb9 && said[1] == 108 && said[2] == 5, "IKLwA? Yes, once");
    vs_device_midi((const uint8_t[]){0xc2, 2}, 2);
    CHECK(st->current == 2, "Program Change 2 picks pattern 3");
    vs_device_midi((const uint8_t[]){0xc0, 20}, 2);
    CHECK(st->current == 2, "Program Change past the patterns is ignored");
    vs_device_midi((const uint8_t[]){0xc0, 0}, 2);
    /* CUdGEL's link: its hits duck and never play, its moves are ours, LINK turns each off */
    #define MSG(...) vs_device_midi((const uint8_t[]){ __VA_ARGS__ }, sizeof (uint8_t[]){ __VA_ARGS__ })
    unsigned h0 = vs_track_hits(0) + vs_track_hits(1) + vs_track_hits(2);
    MSG(0x99, 36, 120); MSG(0x89, 36, 0); vs_render(buf, 128); vs_render(buf, 128);
    CHECK(vs_duck_view() > 100, "its KICK ducks");
    CHECK(vs_track_hits(0) + vs_track_hits(1) + vs_track_hits(2) == h0, "its KICK plays nothing here");
    CHECK(vs_linked(), "and shows as linked");
    MSG(0xb9, 104, 127); CHECK(vs_perf_now() == VS_PERF_DROWN, "its RUPTURE is DROWN");
    MSG(0xb9, 104, 0); CHECK(vs_perf_now() == 0, "until it lets go");
    st->link = 0; MSG(0xb9, 104, 127); CHECK(vs_perf_now() == 0, "MOVES: OWN"); MSG(0xb9, 104, 0);
    MSG(0xc9, 6); CHECK(st->current == 0, "PATTERN: OWN");
    MSG(0xfa); vs_render(buf, 128); CHECK(!vs_running(), "CLOCK: OWN");
    st->link = 7;
    MSG(0xc9, 6); CHECK(st->current == 6, "PATTERN: FOLLOW");
    MSG(0x92, 45, 100); vs_render(buf, 128); CHECK(vs_track_hits(0) + vs_track_hits(1) + vs_track_hits(2) == h0 + 1, "channel 3 plays the DRONE");
    MSG(0x82, 45, 0);
    groove_screen_control(); groove_screen_control();
    printf("flash, project slots + MIDI glue: all checks passed (state %zu bytes, slot %u bytes)\n",
           sizeof(struct vs_state), (unsigned)VS_SLOT_BYTES);
    return 0;
}
