/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * UNNAMED (working title): FM-1 device glue, from CUdGEL's. Replaces fm1_open's app/screen.c.
 *
 * The SDK's main loop calls groove_screen_init() once and
 * groove_screen_control() repeatedly from the control task. This file:
 *   - reads the panel and feeds the platform-neutral UI (velvet/vs_ui.c)
 *   - streams the palette framebuffer to the LCD in 16-row DMA bands
 *   - drives the panel LEDs
 *   - stores the kit + patterns in user Flash (A/B slots, CRC, sequence)
 *   - takes MIDI notes/transport from midi_router.c
 * Audio: board/audio.c calls vs_render() in place of fm1_engine_render(). */
#include <string.h>
#include <stddef.h>
#include "fm1.h"
#include "fm1_engine_control.h"
#include "instrument.h"
#include "version.h"          /* VS_FW_VERSION, set from VERSION by assemble_firmware.sh */
#include "velvet/vs_engine.h"
#include "velvet/vs_ui.h"
#include "velvet/vs_gfx.h"

/* ---------------- Flash storage ----------------
 * CUdGEL has no use for the stock sample bank, so its first sectors
 * hold two save slots. Uploading samples with the M-VAVE workbench while this
 * firmware is installed overwrites them (the CRC then rejects the slot and the
 * default kit loads). */
#define VS_FLASH_BASE   ((uint32_t)GROOVE_SAMPLE_OFFSET)
#define VS_SLOT_SECTORS 3u
#define VS_SLOT_BYTES   (VS_SLOT_SECTORS * FM1_FLASH_SECTOR_BYTES)
/* Not CUdGEL's: neither firmware loads the other's saves by mistake. */
#define VS_MAGIC        0x31444e55u   /* "UND1": working copy (A/B) */
#define VS_PMAGIC       0x50444e55u   /* "UNDP": project slot */
#define VS_VERSION      2u            /* 1: BASS and LEAD had other voices, and there were no bends */
/* Layout: working copy A/B, then VS_SLOTS project slots. */
#define VS_PROJ_BASE    (VS_FLASH_BASE + 2u * VS_SLOT_BYTES)
_Static_assert(GROOVE_SAMPLE_OFFSET + (2u + VS_SLOTS) * 3u * 4096u <= GROOVE_LIBRARY_OFFSET,
               "project slots overlap the stock voice library");

/* Then the tracks' own sounds, VS_SLOTS each: a sector apiece, so a power cut
 * while saving one cannot touch another. */
#define VS_SND_MAGIC    0x53444e55u   /* "UNDS" */
#define VS_SND_VERSION  1u            /* struct vs_sound */
#define VS_SND_BASE     (VS_PROJ_BASE + VS_SLOTS * VS_SLOT_BYTES)
_Static_assert(GROOVE_SAMPLE_OFFSET + ((2u + VS_SLOTS) * 3u + VS_TRACKS * VS_SLOTS) * 4096u <= GROOVE_LIBRARY_OFFSET,
               "sounds overlap the stock voice library");

struct vs_header { uint32_t magic, version, sequence, size, crc; };
_Static_assert(sizeof(struct vs_header) + sizeof(struct vs_state) <= VS_SLOT_BYTES, "save slot too small");

/* The save/load copy */
#define save_buffer (*(struct vs_state *)vs_scratch)
_Static_assert(sizeof(struct vs_state) <= VS_SCRATCH_BYTES, "save copy exceeds scratch");
static uint32_t save_sequence;

/* How much of a save this version and size hold, or 0 for none we know */
static size_t save_bytes(const struct vs_header *h)
{
    const size_t n = h->version == VS_VERSION ? sizeof(struct vs_state) : h->version == 1u ? offsetof(struct vs_state, bend) : 0;
    return h->size == n ? n : 0;
}
static int record_read(uint32_t at, uint32_t magic, struct vs_header *h, struct vs_state *s)
{
    if (fm1_flash_read(at, h, sizeof *h) != FM1_FLASH_OK) return -1;
    if (h->magic != magic) return -1;
    size_t bytes = save_bytes(h);
    if (!bytes) return -1;
    if (fm1_flash_read(at + sizeof *h, s, bytes) != FM1_FLASH_OK) return -1;
    if (vs_crc32(s, bytes) != h->crc) return -1;
    if (h->version == 1u) vs_state_upgrade(s);
    if (!vs_state_valid(s)) return -1;
    return 0;
}
static int slot_read(unsigned slot, struct vs_header *h, struct vs_state *s)
{
    return record_read(VS_FLASH_BASE + slot * VS_SLOT_BYTES, VS_MAGIC, h, s);
}

static void storage_load(void)
{
    struct vs_header h[2];
    int ok0 = slot_read(0, &h[0], &save_buffer) == 0;
    uint32_t seq0 = ok0 ? h[0].sequence : 0;
    struct vs_state *s = vs_state();
    if (ok0) *s = save_buffer;
    int ok1 = slot_read(1, &h[1], &save_buffer) == 0;
    if (ok1 && (!ok0 || (int32_t)(h[1].sequence - seq0) > 0)) { *s = save_buffer; save_sequence = h[1].sequence; }
    else save_sequence = seq0;
    if (ok0 || ok1) vs_engine_apply_all();
}

static int storage_write(uint32_t at, uint32_t magic, uint32_t sequence);
static int storage_save(void)
{
    if (fm1_flash_size() < VS_FLASH_BASE + 2u * VS_SLOT_BYTES) return -1;
    save_buffer = *vs_state();                 /* stable copy: the audio side may change "current" */
    unsigned slot = (save_sequence + 1u) & 1u; /* alternate: the other slot survives a power cut */
    uint32_t at = VS_FLASH_BASE + slot * VS_SLOT_BYTES;
    vs_flash_busy(1);                          /* audio side: no Flash-resident setup now */
    int r = storage_write(at, VS_MAGIC, save_sequence + 1u);
    vs_flash_busy(0);
    if (r == 0) save_sequence += 1u;
    return r;
}

static int storage_write(uint32_t at, uint32_t magic, uint32_t sequence)
{
    for (unsigned k = 0; k < VS_SLOT_SECTORS; ++k)
        if (fm1_flash_erase(at + k * FM1_FLASH_SECTOR_BYTES) != FM1_FLASH_OK) return -1;
    struct vs_header h = { 0xffffffffu, VS_VERSION, sequence, sizeof save_buffer,
                           vs_crc32(&save_buffer, sizeof save_buffer) };
    if (fm1_flash_write(at + sizeof h, &save_buffer, sizeof save_buffer) != FM1_FLASH_OK) return -1;
    if (fm1_flash_write(at, &h, sizeof h) != FM1_FLASH_OK) return -1;
    /* commit last: an interrupted write leaves no valid magic */
    if (fm1_flash_write(at, &magic, sizeof magic) != FM1_FLASH_OK) return -1;
    return 0;
}

/* ---------------- Project slots ---------------- */
static int project_save(unsigned slot)
{
    if (slot >= VS_SLOTS) return -1;
    vs_state()->slot = (uint8_t)slot;
    save_buffer = *vs_state();
    vs_flash_busy(1);
    int r = storage_write(VS_PROJ_BASE + slot * VS_SLOT_BYTES, VS_PMAGIC, 0);
    vs_flash_busy(0);
    if (r == 0) r = storage_save();            /* working copy: boot comes back here */
    return r;
}

static int project_load(unsigned slot)
{
    struct vs_header h;
    if (slot >= VS_SLOTS) return -1;
    if (record_read(VS_PROJ_BASE + slot * VS_SLOT_BYTES, VS_PMAGIC, &h, &save_buffer) != 0) return -1;
    save_buffer.slot = (uint8_t)slot;
    *vs_state() = save_buffer;
    vs_engine_apply_all();
    return storage_save();
}

static int project_erase(unsigned slot)
{
    if (slot >= VS_SLOTS) return -1;
    vs_flash_busy(1);
    int r = fm1_flash_erase(VS_PROJ_BASE + slot * VS_SLOT_BYTES) == FM1_FLASH_OK ? 0 : -1;  /* header sector */
    vs_flash_busy(0);
    return r;
}

static int project_info(unsigned slot, char name[13])
{
    struct vs_header h;
    uint32_t at = VS_PROJ_BASE + slot * VS_SLOT_BYTES;
    name[0] = 0;
    if (slot >= VS_SLOTS || fm1_flash_read(at, &h, sizeof h) != FM1_FLASH_OK) return 0;
    if (h.magic != VS_PMAGIC) return 0;
    if (!save_bytes(&h)) return 0;
    char raw[VS_NAME_LEN];
    if (fm1_flash_read(at + sizeof h + offsetof(struct vs_state, name), raw, sizeof raw) != FM1_FLASH_OK) return 0;
    int n = VS_NAME_LEN;
    while (n > 0 && raw[n - 1] == ' ') --n;     /* trim */
    for (int i = 0; i < n; ++i) name[i] = (raw[i] >= 0x20 && raw[i] <= 0x5f) ? raw[i] : '?';
    name[n] = 0;
    return 1;
}

/* ---------------- A track's sounds ---------------- */
static int sound_store(unsigned n, struct vs_sound *s, int act)
{
    const uint32_t at = VS_SND_BASE + n * FM1_FLASH_SECTOR_BYTES;
    struct vs_header h;
    if (n >= VS_TRACKS * VS_SLOTS || fm1_flash_size() < VS_SND_BASE + VS_TRACKS * VS_SLOTS * FM1_FLASH_SECTOR_BYTES) return -1;
    if (act == VS_SND_READ)
        return fm1_flash_read(at, &h, sizeof h) == FM1_FLASH_OK && h.magic == VS_SND_MAGIC && h.version == VS_SND_VERSION && h.size == sizeof *s
            && fm1_flash_read(at + sizeof h, s, sizeof *s) == FM1_FLASH_OK && vs_crc32(s, sizeof *s) == h.crc ? 0 : -1;
    vs_flash_busy(1);
    int r = fm1_flash_erase(at);
    if (r == FM1_FLASH_OK && act == VS_SND_WRITE) {
        h = (struct vs_header){ VS_SND_MAGIC, VS_SND_VERSION, 0, sizeof *s, vs_crc32(s, sizeof *s) };
        r = fm1_flash_write(at + sizeof h, s, sizeof *s);
        if (r == FM1_FLASH_OK) r = fm1_flash_write(at, &h, sizeof h);    /* last: a cut write leaves an empty slot */
    }
    vs_flash_busy(0);
    return r == FM1_FLASH_OK ? 0 : -1;
}

#include "velvet/vs_midi.h"   /* vs_device_midi: CUdGEL's link, clock, keyboards */

void groove_screen_mmc(unsigned command)
{
    if (command == 1) vs_transport(0);           /* MMC stop */
    else if (command == 2 || command == 3) vs_transport(1); /* play / deferred play */
}
void groove_screen_tap(uint32_t now) { (void)now; }

/* ---------------- Boot progress stripes ----------------
 * Diagnostics until the first frame is on screen: one 8-pixel stripe per
 * startup step, top to bottom. The first full frame paints over them.
 *   dark red: init entered   orange: engine   yellow: storage   green: UI
 *   blue: main loop reached  white: first frame drawn (about to stream) */
static uint8_t first_frame_sent;
static void progress(unsigned step, uint16_t rgb565)
{
    if (first_frame_sent || fm1_screen_pending() > 0) return;
    fm1_screen_fill(0, step * 8u, FM1_SCREEN_WIDTH, 8, rgb565);
}

/* ---------------- LCD streaming ---------------- */
#define BAND_ROWS 16u
_Static_assert(FM1_SCREEN_WIDTH * BAND_ROWS <= FM1_SCREEN_DMA_PIXELS, "band too large");
/* One band buffer: a band is only refilled once the previous DMA has finished. */
static uint16_t band_buf[FM1_SCREEN_WIDTH * BAND_ROWS] __attribute__((aligned(4)));
static int band_next = -1;          /* next band to send, -1 when idle */
static uint32_t frame_at;
#define N_BANDS (FM1_SCREEN_HEIGHT / BAND_ROWS)
/* Only bands whose pixels changed are sent: a frame that moves one playhead
 * streams one or two bands instead of fifteen, so what you see trails the
 * sequencer by far less. */
static uint32_t band_sent[N_BANDS], band_now[N_BANDS];
static uint8_t bands_valid;
#define FRAME_MS 20u                         /* ~50 fps ceiling: its frames are cheap */

static void band_fill(uint16_t *buf, unsigned band)
{
    for (unsigned r = 0; r < BAND_ROWS; ++r)
        vs_gfx_row_rgb565((int)(band * BAND_ROWS + r), &buf[r * FM1_SCREEN_WIDTH]);
}

/* A hash of what a band will look like: its pixels plus the row effects
 * that touch it (invert, shake, flicker everywhere; the roll bar nearby). */
static uint32_t band_hash(unsigned band)
{
    const struct vs_crt *c = &vs_crt_state;
    int y0 = (int)(band * BAND_ROWS), y1 = y0 + (int)BAND_ROWS;
    uint32_t h = 2166136261u ^ (uint32_t)c->invert ^ (uint32_t)c->flicker << 1 ^ (uint32_t)(c->shake + 8) << 4;
    if (c->roll_y + 10 > y0 && c->roll_y - 10 < y1) h ^= (uint32_t)(c->roll_y + 64) << 12;
    const uint32_t *p = (const uint32_t *)&vs_fb[band * BAND_ROWS * VS_W];
    for (unsigned i = 0; i < BAND_ROWS * VS_W / 4; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

static int next_dirty(int from)
{
    for (int b = from; b < (int)N_BANDS; ++b)
        if (!bands_valid || band_now[b] != band_sent[b]) return b;
    return -1;
}

static void lcd_pump(uint32_t now)
{
    if (band_next < 0) {
        if (now - frame_at < FRAME_MS) return;
        frame_at = now;
        vs_ui_draw(now);
        if (!first_frame_sent) { progress(5, 0xFFFF); first_frame_sent = 1; }   /* white */
        for (unsigned b = 0; b < N_BANDS; ++b) band_now[b] = band_hash(b);
        band_next = next_dirty(0);
        if (band_next < 0) bands_valid = 1;
    }
    /* Submit as many bands as the DMA accepts this call. */
    while (band_next >= 0) {
        int pending = fm1_screen_pending();
        if (pending > 0) return;              /* still busy: come back next call */
        uint16_t *buf = band_buf;
        band_fill(buf, (unsigned)band_next);
        int r = fm1_screen_submit(0, (unsigned)band_next * BAND_ROWS, FM1_SCREEN_WIDTH, BAND_ROWS,
                                  buf, FM1_SCREEN_WIDTH * BAND_ROWS);
        if (r == 1) return;                   /* busy, buffer untouched: retry later */
        if (r < 0) { band_next = -1; bands_valid = 0; return; }   /* transport error: resend everything */
        band_sent[band_next] = band_now[band_next];
        band_next = next_dirty(band_next + 1);
        if (band_next < 0) bands_valid = 1;
    }
}

/* ---------------- LEDs ---------------- */
static uint8_t led_shown[41];
static void leds_update(void)
{
    uint8_t want[41];
    vs_ui_leds(want);
    for (unsigned i = 0; i < 41; ++i)
        if (want[i] != led_shown[i]) { fm1_led_set(i, want[i]); led_shown[i] = want[i]; }
}

/* ---------------- Health ---------------- */
static uint32_t health_at, overruns_seen;
static void health_check(uint32_t now)
{
    if (now - health_at < 500u) return;
    health_at = now;
    struct fm1_audio_stats a;
    fm1_audio_stats_read(&a);
    if (a.overruns != overruns_seen) {
        overruns_seen = a.overruns;
        vs_ui_notice("AUDIO OVERLOAD", now, 1500);
    }
}

/* ---------------- SDK link contract ----------------
 * fm1_open's Build.ps1 (hash-pinned) requires these runtime symbols to be in
 * the image. The stock screen reached them through its Bluetooth menu; this
 * one does not, so keep them referenced or the linker drops them. */
void *volatile vs_sdk_keep;
static void sdk_keep(void)
{
    static void *const keep[] = {
        (void *)fm1_ble_set_role, (void *)fm1_ble_scan, (void *)fm1_ble_connect,
        (void *)fm1_ble_disconnect, (void *)fm1_ble_get_status, (void *)fm1_ble_get_device,
        (void *)fm1_ble_forget_bonds, (void *)fm1_bluetooth_configure, (void *)fm1_bluetooth_get_status,
    };
    for (unsigned i = 0; i < sizeof keep / sizeof keep[0]; ++i) vs_sdk_keep = keep[i];
}

/* ---------------- SDK entry points ---------------- */
void groove_screen_init(void)
{
    sdk_keep();
    fm1_controls_init();
    for (unsigned key = 0; key < 41; ++key) fm1_led_set(key, 0);
    memset(led_shown, 0, sizeof led_shown);
    fm1_screen_init();
    fm1_screen_fill(0, 0, FM1_SCREEN_WIDTH, FM1_SCREEN_HEIGHT, 0x3800);   /* sign of life: dark red */
    vs_engine_init();
    progress(1, 0xFC00);                       /* orange */
    storage_load();
    progress(2, 0xFFE0);                       /* yellow */
    static const struct vs_ui_hooks hooks = { storage_save, project_save, project_load, project_erase, project_info, sound_store };
    vs_ui_init(&hooks);
    progress(3, 0x07E0);                       /* green */
    struct fm1_audio_stats a;
    fm1_audio_stats_read(&a);
    overruns_seen = a.overruns;
    health_at = frame_at = fm1_millis();
    band_next = -1;
}

void groove_screen_control(void)
{
    static uint8_t entered;
    if (!entered) { entered = 1; progress(4, 0x001F); }   /* blue */
    struct fm1_controls c;
    fm1_controls_read(&c);
    struct vs_input in;
    in.keys = c.keys;
    in.buttons = c.buttons;
    for (unsigned i = 0; i < 7; ++i) in.enc[i] = c.encoders[i];
    in.knob = c.knob;
    in.battery = c.battery;
    uint32_t now = fm1_millis();
    /* MASTER knob -> SDK output level. The output stage scales by this, so
     * without it the FM-1 is silent (the stock screen did the same). */
    if (groove_master_update(c.knob)) {
        char note[16] = "VOLUME ";
        unsigned level = fm1_engine_output_level() * 100u / 127u, n = 7;
        if (level >= 100) note[n++] = '1';
        if (level >= 10) note[n++] = (char)('0' + (level / 10) % 10);
        note[n++] = (char)('0' + level % 10); note[n] = 0;
        vs_ui_notice(note, now, 900);
    }
    vs_midi_poll();
    vs_ui_update(&in, now);
    leds_update();
    health_check(now);
    lcd_pump(now);
}
