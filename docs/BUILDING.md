# Building, testing and releasing

## Layout

```
engine/     vs_engine.[ch]   sound, sequencer, stock projects and built-in sounds (fixed-point C)
ui/         vs_ui.[ch]       panel logic; vs_draw.h every screen; vs_gfx.[ch] framebuffer, font, palette
firmware/   screen.c         FM-1 glue: flash storage, LCD, LEDs; vs_midi.h is MIDI in
host/                        tests that run on a PC
web/                         the browser build; two-box/ plays it with CUdGEL
                             bluetooth-test.html: a computer plays CUdGEL's part over Bluetooth MIDI, and times the answers
tools/      assemble_firmware.sh, run_tests.sh, doc_screens.sh, and the checks they and CI run
```

## Tests

`tools/run_tests.sh` (Linux, gcc and clang, under a minute; downloads fm1_open on the first run) runs every host check side by
side: the stock projects, the TANK, the voices, the bends, the built-in sounds, HOME's knobs, the sequencer, the patterns' sounds, the clock, every
screen, saves and MIDI, under ASan/UBSan, and a type-check of the assembled device tree. `tools/run_tests.sh seq clock` runs only
those two. Each one's output is in `build/logs/`.

**The sound is pinned.** `host/golden_test.c` holds a checksum of each stock project and of each track's built-in sounds. If one
changes, the sound changed. Put the new sum in only when that was the point.

`tools/doc_screens.sh` (needs Python's Pillow) makes the guide's pictures with the firmware's own drawing code. It writes the ones
the docs show to `docs/screens/` and the rest to `build/`.

## Firmware

The real compiler is JieLi's 2.5.3, on Windows. CI (`.github/workflows/build.yml`) downloads it, checks it against a fixed
SHA-256, and builds M-VAVE's [fm1_open](https://github.com/M-VAVE/fm1_open) at a pinned commit plus these sources.

| Trigger | What happens |
|---|---|
| Pull request | The tests and a full build. Nothing is published |
| *Actions > Build firmware > Run workflow*, on any branch | The same, and `IKLwA-FM1.fwsc` goes to the `iklwa-preview` branch |

The build's summary shows the flash and heap left. The build fails if the image is too big, the heap too small, or anything the
audio interrupt uses is not in RAM (`tools/check_audio_ram.py`). There is no release job yet.

By hand, on Windows with that toolchain:

```powershell
sh tools/assemble_firmware.sh build/fm1-synth    # in WSL or Git Bash
cd build/fm1-synth
./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'
# -> build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc
```

## Limits

- **Flash:** the image must stay under 453,921 bytes.
- **RAM:** boot needs about 117 KB of free heap. The TANK's `TK_SIZE` is the first thing to shrink. The
  screen is one bit a pixel (`ui/vs_gfx.h`), 7,200 bytes.
- Integers only in the audio path: a float in the audio interrupt freezes the device.
- `vs_render` and everything it calls or reads stays in RAM (`VS_AUDIO_CODE`, `VS_AUDIO_DATA`), because it keeps running while
  flash is being written.
- **Saves** are a versioned copy of `struct vs_state`, with their own magic, so CUdGEL's saves never load here or the other
  way round. To add a field, append it, raise `VS_VERSION` in `firmware/screen.c`, and keep loading the older size.
  Version 1 had other BASS and LEAD voices and no bends, and version 2 one sound for every pattern; `vs_state_upgrade` carries
  them over.
- **A sound for every pattern:** `param`, `mparam`, `lfo` and `bend` in `struct vs_state` are the sound in use, and `kit[]` holds
  every pattern's. The control loop works out the next pattern's coefficients ahead of time (`vs_lfo_tick`), the audio side takes
  them on the pattern's first step (`kit_flip`), and the control loop then moves the settings. Tempo, swing, key and scale are the
  project's.
- **What the stock firmware loses:** `tools/assemble_firmware.sh` cuts parts of fm1_open that never run here (its projects, its
  editor commands, its factory voices, its sample bank) and takes them off the list `Build.ps1` checks. The stock instrument's own code is in a
  prebuilt library and stays.
- **Version:** the `VERSION` file only (`X.Y.Z`, one digit each). It sets the boot screen and the update identity,
  `FM-1_85XYYZZ`. CUdGEL has the `84` band and M-VAVE's own builds use `FM-1_80000NN`.

This repository was split from CUdGEL's `claude/unnamed-synth` branch, history included. Much of the sequencer code started
there and keeps its function names, so a fix can still be carried across by hand.
