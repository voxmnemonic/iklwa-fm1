#!/bin/sh
# Host checks: the stock projects, the TANK, the sequencer, the clock, every
# screen, saves and MIDI (all under ASan/UBSan), then a type-check of the
# assembled device tree.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
SAN="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined"
for t in render_demo tank_test seq_test clock_test; do gcc $SAN -o build/$t host/$t.c engine/vs_engine.c -lm; done
for p in 0 1 2; do for q in 0 1 2; do ./build/render_demo build/p$p$q.wav $p $q 8; done; done
./build/tank_test
gcc $SAN -o build/tank_tone_test host/tank_tone_test.c -lm
./build/tank_tone_test
gcc $SAN -Wno-unused-function -o build/voice_test host/voice_test.c -lm
./build/voice_test
gcc $SAN -Wno-unused-function -o build/bend_test host/bend_test.c ui/vs_ui.c ui/vs_gfx.c -lm
./build/bend_test
gcc $SAN -Wno-unused-function -o build/sound_test host/sound_test.c ui/vs_ui.c ui/vs_gfx.c -lm
./build/sound_test
gcc $SAN -o build/home_test host/home_test.c engine/vs_engine.c ui/vs_ui.c ui/vs_gfx.c -lm
./build/home_test
./build/seq_test
./build/clock_test
gcc $SAN -o build/doc_screens host/doc_screens.c engine/vs_engine.c ui/vs_ui.c ui/vs_gfx.c -lm && ./build/doc_screens
T=build/fm1-synth
PIN=$(sed -n 's/^FM1_OPEN_COMMIT=\([0-9a-f]*\).*/\1/p' tools/assemble_firmware.sh)
[ "$(git -C "$T" rev-parse HEAD 2>/dev/null)" = "$PIN" ] || tools/assemble_firmware.sh "$T"   # none yet, or another SDK
# a tree from an earlier run: bring in today's sources (as assemble_firmware.sh does)
cp engine/vs_engine.c engine/vs_engine.h engine/vs_tables.h ui/vs_gfx.c ui/vs_gfx.h ui/vs_ui.h ui/vs_draw.h firmware/vs_midi.h "$T/app/velvet/"
sed 's|#include "../engine/vs_engine.h"|#include "vs_engine.h"|' ui/vs_ui.c > "$T/app/velvet/vs_ui_unit.h"
{ cat firmware/screen.c; printf '\n/* Panel UI, compiled here for -Oz (see assemble_firmware.sh) */\n#include "velvet/vs_ui_unit.h"\n'; } > "$T/app/screen.c"
gcc $SAN -DFM1_HOST_TEST -Wno-unused-function -I$T/sdk/include -I$T/app/synth -I$T/sdk/config \
    -I$T/app -I$T/app/board -o build/flash_test host/flash_test.c engine/vs_engine.c ui/vs_ui.c ui/vs_gfx.c -lm
./build/flash_test
# Device sources against the SDK headers (syntax/type only; the real compiler is JieLi's)
RD=$(clang -print-resource-dir)/include
for f in app/screen.c app/velvet/vs_engine.c app/velvet/vs_gfx.c app/board/audio.c app/midi_router.c app/transfer.c; do
  clang --target=armv7m-none-eabi -fsyntax-only -nostdinc -isystem "$RD" -ffreestanding -D__GCC_PI32V2__ \
    -fms-extensions -Wall -Wextra -Wno-unused-parameter -Wno-unknown-attributes -Wno-ignored-attributes -Wno-unused-label -Wno-unused-function \
    -I$T/sdk/include -I$T/sdk/include/libc -I$T/app/synth -I$T/sdk/config -I$T/app -I$T/app/board "$T/$f"
done
echo "all host checks passed"
