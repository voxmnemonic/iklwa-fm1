# Building

Laid out like CUdGEL, with the same function names where the code is shared (sequencer, locks, LFOs, song, dirt, saves),
so a fix can move between the two.

- `engine/vs_engine.c`: sound and sequencer. The voices, chorus, TANK and duck are this firmware's own.
- `ui/`: panel logic (`vs_ui.c`) and screens (`vs_draw.h`). `firmware/`: FM-1 glue; `vs_midi.h` is MIDI in.
- `tools/run_tests.sh`: every host check. `tools/doc_screens.sh`: the guide's pictures.
- `tools/assemble_firmware.sh`: M-VAVE's fm1_open (pinned) plus these sources, for JieLi's compiler on Windows.
- CI: pull requests get the tests and a full build. *Actions > Build firmware > Run workflow*, on any branch, also puts
  the file on the `unnamed-preview` branch.
- This repository was split from CUdGEL's `claude/unnamed-synth` branch, history included.

Limits: 453,921 bytes of flash, about 117 KB of heap free at boot (the TANK's `TK_SIZE` is the first thing to shrink),
integers only in the audio path, and `vs_render` with everything it calls in RAM. Update identity: `FM-1_85XYYZZ`.
Saves are version 1 (`VS_VERSION`), with their own magic: neither firmware loads the other's.
