#!/bin/sh
# Assemble a buildable FM-1 firmware tree: M-VAVE's fm1_open (pinned) with the
# engine, UI and device glue of this firmware dropped in.
#
#   tools/assemble_firmware.sh [output-dir]
#   tools/assemble_firmware.sh --sources output-dir    only our sources, into a tree made before
#
# Then build that tree with M-VAVE's documented toolchain (Windows, JieLi
# 2.5.3): sdk/Build.ps1 -FirmwareOnly -Toolchain C:\JL\pi32
# or let CI do it (docs/BUILDING.md).
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
ONLY=; if [ "${1:-}" = --sources ]; then ONLY=1; shift; fi
OUT=${1:-"$HERE/build/fm1-synth"}
FM1_OPEN_URL=https://github.com/m-vave/fm1_open.git
FM1_OPEN_COMMIT=b108106635303cba1303393f4bb7e387c41e5ded   # V14 as of 2026-12-21
# python3 on Linux/macOS; plain "python" on Windows runners
PY=${PYTHON:-$(command -v python3 || command -v python)}
GIT_CLONE_FLAGS="-c core.autocrlf=false"

# 1. Our own sources: engine and UI (shared with the host tests and the browser
# build), and the device glue, which replaces the stock screen
sources() {
  mkdir -p "$OUT/app/velvet"
  cp "$HERE"/engine/vs_engine.c "$HERE"/engine/vs_engine.h "$HERE"/ui/vs_gfx.c "$HERE"/ui/vs_gfx.h "$HERE"/ui/vs_ui.h \
     "$HERE"/ui/vs_draw.h "$HERE"/firmware/vs_midi.h "$OUT/app/velvet/"
  # The panel UI runs only in the control loop, so it is compiled inside
  # app/screen.c, the unit Build.ps1 builds with -Oz (size) instead of -O2.
  # A non-.c name keeps Build.ps1 from also compiling it on its own.
  sed 's|#include "../engine/vs_engine.h"|#include "vs_engine.h"|' "$HERE/ui/vs_ui.c" > "$OUT/app/velvet/vs_ui_unit.h"
  { cat "$HERE/firmware/screen.c"
    printf '\n/* Panel UI, compiled here for -Oz (see assemble_firmware.sh) */\n#include "velvet/vs_ui_unit.h"\n'; } > "$OUT/app/screen.c"
}
if [ -n "$ONLY" ]; then sources; exit; fi

rm -rf "$OUT"
git $GIT_CLONE_FLAGS clone --quiet "$FM1_OPEN_URL" "$OUT"
git -C "$OUT" checkout --quiet "$FM1_OPEN_COMMIT"

sources

# 2. The stock files that need a change
# Audio: render the synth instead of the stock instrument
"$PY" - "$OUT" "$HERE/VERSION" <<'PY'
import sys, pathlib
root = pathlib.Path(sys.argv[1])

def patch(rel, pairs):
    p = root / rel
    s = p.read_text(encoding='utf-8')
    for old, new in pairs:
        if old not in s:
            sys.exit(f"patch failed: {rel}: {old!r} not found (fm1_open changed?)")
        s = s.replace(old, new, 1)
    p.write_text(s, encoding='utf-8', newline='')

patch("app/board/audio.c", [
    ('#include "audio_output.h"\n', '#include "audio_output.h"\n#include "velvet/vs_engine.h"\n'
     'volatile unsigned vs_stock_engine;   /* never set: keeps fm1_engine_render linked */\n'),
    ("    /* The library renders the instrument; APP mixes external audio. */\n"
     "    if (fm1_engine_render(rendered, FM1_BLOCK_FRAMES) != 0) {\n"
     "        ++statistics.overruns;\n"
     "        return;\n"
     "    }\n",
     "    /* the synth renders the instrument; APP mixes external audio.\n"
     "     * The stock engine stays linked (Build.ps1 requires it in SRAM) but\n"
     "     * never runs: vs_stock_engine is always 0. */\n"
     "    if (vs_stock_engine) { if (fm1_engine_render(rendered, FM1_BLOCK_FRAMES) != 0) return; }\n"
     "    else vs_render(rendered, FM1_BLOCK_FRAMES);\n"),
])
patch("app/midi_router.c", [
    ("void fm1_app_midi_received(unsigned source, const uint8_t *m, size_t n)\n{",
     "void vs_device_midi(const uint8_t *m, size_t n);\n"
     "void fm1_app_midi_received(unsigned source, const uint8_t *m, size_t n)\n{"),
    ("    (void)fm1_midi_post(m, n);\n", "    vs_device_midi(m, n);\n"),
])
# M-VAVE's project editor (SysEx commands 1-10 and DX7 voice dumps) edits the
# stock instrument, which never plays here. Refusing them drops about 4 KB.
# The sample bank goes too: our saves are in its place, and an upload would
# erase them. Kept: status, MMC, and the update protocol (the SDK's own).
patch("app/samples.c", [
    ("    unbind();\n    state = total = position = 0;\n    checksum = ~0U;\n    state = 1;\n", "    state = 0;   /* no bank */\n"),
    ("    if (state == 3 && fm1_millis() - changed_at > 10000U)\n", "    return;\n    if (state == 3 && fm1_millis() - changed_at > 10000U)\n"),
])
patch("app/transfer.c", [
    ("    if (cmd == 12 && n == 4) return groove", "    if (cmd >= 12 && cmd <= 16) return r;   /* no sample bank */\n    if (cmd == 12 && n == 4) return groove"),
    ("    if (cmd == 1 && n == 2) {\n", "    if (cmd) return r;   /* no stock projects */\n    if (cmd == 1 && n == 2) {\n"),
    ("    if (message[1] == 0x43) {\n", "    if (message[1] == 0x43) goto discard;   /* no DX7 voices */\n    if (0) {\n"),
])
# The stock groovebox's own projects would load at every boot into an engine that
# never plays. Without that, its storage code (about 6 KB of flash) drops out.
# Kept: the saved radio settings, which Bluetooth MIDI uses.
p = root / "app/project.c"
s = p.read_text(encoding="utf-8")
head, poll = s[:s.index("void groove_project_poll(void)")], s[s.index("void groove_project_poll(void)"):]
marks = ["    if (session_pending == 2) {\n", "    if (role_pending == 2) {\n", "    if (settings_dirty && "]
if any(poll.count(m) != 1 for m in marks): sys.exit("patch failed: project.c: groove_project_poll (fm1_open changed?)")
a, b, c = (poll.index(m) for m in marks)
p.write_text(head + poll[:a] + "    restore_pending = 0;   /* no stock projects */\n" + poll[b:c] + "}\n", encoding="utf-8", newline="")
# Build.ps1 insists on that code, and the SDK's manifest on Build.ps1.
import hashlib
ps, mf = root / "sdk/Build.ps1", root / "sdk/manifest.json"
old = hashlib.sha256(ps.read_bytes()).hexdigest()
patch("sdk/Build.ps1", [("'groove_tuning_capture','groove_tuning_apply','groove_project_apply_edit')", "'groove_tuning_capture')")])
patch("sdk/manifest.json", [(old, hashlib.sha256(ps.read_bytes()).hexdigest())])
# Version and update identity, both from the VERSION file (X.Y.Z):
#   FM1_RELEASE_VERSION  "V" + X Y Z      0.1.0 -> V10   (Build.ps1 accepts V01..V999)
#   FM1_UPDATE_PRODUCT   FM-1_85XYYZZ     0.1.0 -> FM-1_8500100
# Build.ps1 only accepts FM-1_8 + six digits. M-VAVE's own open builds use
# FM-1_80000NN (V14 = FM-1_8000014) and several community firmwares FM-1_8XXYYZZ
# (FM-1_801....), CUdGEL the "4" band, and this one "5": installers can then tell it apart
# from stock and see which version is on the FM-1. See docs/BUILDING.md.
import re
ver = pathlib.Path(sys.argv[2]).read_text(encoding='utf-8').strip()
m = re.fullmatch(r"(\d)\.(\d)\.(\d)", ver)
if not m:
    sys.exit(f"VERSION must be X.Y.Z with single digits (V{{XYZ}} must fit V01..V999), got {ver!r}")
x, y, z = (int(g) for g in m.groups())
release = f"V{x}{y}{z}" if x else f"V{y}{z}"   # Build.ps1 takes no leading zero before three digits
product = f"FM-1_85{x}{y:02d}{z:02d}"
patch("app/version.h", [
    ('#define FM1_RELEASE_VERSION "V14"', f'#define FM1_RELEASE_VERSION "{release}"'),
    ('#define FM1_UPDATE_PRODUCT "FM-1_8000014"', f'#define FM1_UPDATE_PRODUCT "{product}"\n#define VS_FW_VERSION "{ver}"   /* the boot screen shows it */'),
])
print(f"version {ver}: {release}, update identity {product}")
print("patched audio.c, midi_router.c, version.h")
PY

# 3. The stock DX7 factory bank (128 voices, ~10 KB of flash and a 16 KB RAM
# copy) is never played, since the synth renders the audio. Keep one
# voice, served for every program, to make room.
"$PY" - "$OUT" <<'PY'
import sys, pathlib, re
root = pathlib.Path(sys.argv[1]) / "app"
inc = (root / "fm_factory.inc").read_text(encoding="utf-8")
data = [int(x) for x in re.search(r"factory_packed\[\] = \{(.*?)\};", inc, re.S).group(1).replace("\n", " ").split(",") if x.strip()]
out, at = [], 0
while len(out) < 128:                      # the same decoder as fm_factory.c
    t = data[at]; at += 1
    if t < 128: out.append(t); continue
    low = data[at]; at += 1; dist = low & 127
    if low & 128: dist |= data[at] << 7; at += 1
    for _ in range(t - 128 + 3): out.append(out[-dist])
voice = out[:128]
assert all(v < 128 for v in voice)
(root / "fm_factory.inc").write_text(
    "/* The first factory voice only (see assemble_firmware.sh). */\n"
    "static const uint8_t factory_packed[] = {\n    " + ",".join(map(str, voice)) + "\n};\n", encoding="utf-8")
c = (root / "fm_factory.c").read_text(encoding="utf-8")
for old, new in [("static uint8_t factory_raw[FM1_FM_PROGRAMS*128];", "static uint8_t factory_raw[128];"),
                 ("return factory_raw+(program%FM1_FM_PROGRAMS)*128;", "(void)program; return factory_raw;")]:
    if old not in c: sys.exit(f"patch failed: fm_factory.c: {old!r}")
    c = c.replace(old, new, 1)
(root / "fm_factory.c").write_text(c, encoding="utf-8", newline="")
print("factory bank cut to one voice")
PY

echo "assembled: $OUT"
