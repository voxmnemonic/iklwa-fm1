#!/bin/sh
# Host checks: the stock projects, the TANK, the sequencer, the clock, every
# screen, saves and MIDI (all under ASan/UBSan), then a type-check of the
# assembled device tree. They run side by side, each into build/logs/, and are
# printed in order. tools/run_tests.sh <name>... runs only those.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/logs
SAN="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wno-unused-function"
UI="ui/vs_ui.c ui/vs_gfx.c"
T=build/fm1-synth

# most tests include vs_engine.c themselves; the others link it
host() { n=$1; shift; gcc $SAN -o "build/$n" "host/$n.c" "$@" -lm; }
t_tables()      { python3 tools/check_tables.py; }
t_golden()      { gcc -O2 -Wno-unused-function -o build/golden_test host/golden_test.c -lm; ./build/golden_test; }
t_render()      { host render_demo engine/vs_engine.c; for p in 0 1 2 3; do for q in 0 1 2 3 4 5; do ./build/render_demo build/p$p$q.wav $p $q 4; done; done; }
t_tank()        { host tank_test engine/vs_engine.c; ./build/tank_test; }
t_tank_tone()   { host tank_tone_test; ./build/tank_tone_test; }
t_voice()       { host voice_test; ./build/voice_test; }
t_bend()        { host bend_test $UI; ./build/bend_test; }
t_sound()       { host sound_test $UI; ./build/sound_test; }
t_home()        { host home_test engine/vs_engine.c $UI; ./build/home_test; }
t_talk()        { host talk_test engine/vs_engine.c ui/vs_gfx.c; ./build/talk_test; }
t_seq()         { host seq_test engine/vs_engine.c; ./build/seq_test; }
t_kit()         { host kit_test $UI; ./build/kit_test; }
t_clock()       { host clock_test; ./build/clock_test; }
t_doc_screens() { host doc_screens engine/vs_engine.c $UI; ./build/doc_screens; }
t_flash()       { gcc $SAN -DFM1_HOST_TEST $INC -o build/flash_test host/flash_test.c engine/vs_engine.c $UI -lm; ./build/flash_test; }
# Device sources against the SDK headers (syntax and types only; the real compiler is JieLi's)
t_device() {
  RD=$(clang -print-resource-dir)/include
  for f in app/screen.c app/velvet/vs_engine.c app/velvet/vs_gfx.c app/board/audio.c app/midi_router.c app/transfer.c; do
    clang --target=armv7m-none-eabi -fsyntax-only -nostdinc -isystem "$RD" -ffreestanding -D__GCC_PI32V2__ \
      -fms-extensions -Wall -Wextra -Wno-unused-parameter -Wno-unknown-attributes -Wno-ignored-attributes -Wno-unused-label \
      -Wno-unused-function -I$T/sdk/include/libc $INC "$T/$f"
  done
  echo "device sources: types check"
}

INC="-I$T/sdk/include -I$T/app/synth -I$T/sdk/config -I$T/app -I$T/app/board"
PIN=$(sed -n 's/^FM1_OPEN_COMMIT=\([0-9a-f]*\).*/\1/p' tools/assemble_firmware.sh)
[ "$(git -C "$T" rev-parse HEAD 2>/dev/null)" = "$PIN" ] || tools/assemble_firmware.sh "$T"   # none yet, or another SDK
tools/assemble_firmware.sh --sources "$T"                                                      # today's sources, in an older tree

ALL="tables golden render tank tank_tone voice bend sound home talk seq kit clock doc_screens flash device"
[ $# -gt 0 ] || set -- $ALL
for t; do ( set -e; "t_$t" ) > "build/logs/$t" 2>&1 & eval "pid_$t=$!"; done
bad=
for t; do
  eval "wait \$pid_$t" && r=ok || { r=FAILED; bad="$bad $t"; }
  echo "== $t: $r"; cat "build/logs/$t"
done
[ -z "$bad" ] || { echo "FAILED:$bad"; exit 1; }
[ "$*" = "$ALL" ] && echo "all host checks passed" || echo "passed: $*"
