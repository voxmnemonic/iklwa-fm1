# IKLwA: synth firmware for the M-VAVE FM-1

Read docs/BUILDING.md first. The name is spelled **IKLwA**, small w; it is on the boot and LINK screens (ui/vs_draw.h), README and CI.
- A separate firmware from CUdGEL (voxmnemonic/CUdGEL, drums), with its own repository, docs, builds and releases. Never
  change CUdGEL from here. The two still feel alike: same page, same button, same gesture; a new gesture must not mean
  something else there.
- What arrives over the link is listed in docs/HOW-TO-PLAY.md (MIDI); firmware/vs_midi.h takes it. CUdGEL sends it, so do
  not change it on this side alone.
- Integers only in the audio path; audio code and its tables stay in RAM. Run tools/run_tests.sh for every change.
- host/golden_test.c pins the sound of the stock projects and built-in sounds, which Vox approved by ear. Change a sum only when
  the sound was meant to change.
- Real compiler: CI only. Quote its flash and heap numbers.
- `main` is the synth. Branch from it, one change per pull request, with a player-facing line in CHANGELOG.md.
- Screen or control changed: update docs/HOW-TO-PLAY.md and run tools/doc_screens.sh.
