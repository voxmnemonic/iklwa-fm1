# Building, testing and releasing

## Layout

```
engine/     vs_engine.[ch]   sound and sequencer (fixed-point C); vs_tables.h from tools/gen_tables.py
ui/         vs_ui.[ch]       panel logic; vs_draw.h every screen; vs_gfx.[ch] framebuffer, font, palette
firmware/   screen.c         FM-1 glue: flash storage, LCD, LEDs; vs_midi.h is MIDI in
host/                        tests that run on a PC
web/                         the browser build; two-box/ plays it with CUdGEL
tools/      assemble_firmware.sh, run_tests.sh, doc_screens.sh, gen_tables.py
```

## Tests

`tools/run_tests.sh` (Linux, gcc and clang, about a minute; downloads fm1_open on the first run) runs every host check: the
demo patterns, the TANK, the voices, the bends, the built-in sounds, HOME's knobs, the sequencer, the clock, every screen,
saves and MIDI, under ASan/UBSan, then a type-check of the
assembled device tree. `tools/doc_screens.sh` (needs Python's Pillow) makes the guide's pictures.

## Firmware

The real compiler is JieLi's 2.5.3, on Windows. CI (`.github/workflows/build.yml`) downloads it, checks it against a fixed
SHA-256, and builds M-VAVE's [fm1_open](https://github.com/M-VAVE/fm1_open) at a pinned commit plus these sources.

| Trigger | What happens |
|---|---|
| Pull request | The tests and a full build. Nothing is published |
| *Actions > Build firmware > Run workflow*, on any branch | The same, and `UNNAMED-FM1.fwsc` goes to the `unnamed-preview` branch |

The build's summary shows the flash and heap left. There is no release job yet.

By hand, on Windows with that toolchain:

```powershell
sh tools/assemble_firmware.sh build/fm1-synth    # in WSL or Git Bash
cd build/fm1-synth
./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'
# -> build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc
```

## Limits

- **Flash:** the image must stay under 453,921 bytes.
- **RAM:** boot needs about 117 KB of free heap. The TANK's `TK_SIZE` is the first thing to shrink.
- Integers only in the audio path: a float in the audio interrupt freezes the device.
- `vs_render` and everything it calls or reads stays in RAM (`VS_AUDIO_CODE`, `VS_AUDIO_DATA`), because it keeps running while
  flash is being written.
- **Saves** are a versioned copy of `struct vs_state`, with their own magic, so CUdGEL's saves never load here or the other
  way round. To add a field, append it, raise `VS_VERSION` in `firmware/screen.c`, and keep loading the older size.
  Version 1 had other BASS and LEAD voices and no bends; `vs_state_upgrade` carries it over.
- **What the stock firmware loses:** `tools/assemble_firmware.sh` cuts parts of fm1_open that never run here (its projects, its
  editor commands, its factory voices) and takes them off the list `Build.ps1` checks. The stock instrument's own code is in a
  prebuilt library and stays.
- **Version:** the `VERSION` file only (`X.Y.Z`, one digit each). It sets the boot screen and the update identity,
  `FM-1_85XYYZZ`. CUdGEL has the `84` band and M-VAVE's own builds use `FM-1_80000NN`.

This repository was split from CUdGEL's `claude/unnamed-synth` branch, history included. Much of the sequencer code started
there and keeps its function names, so a fix can still be carried across by hand.
