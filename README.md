# IKLwA

*by VoXTECH*

**A dark little synth for the M-VAVE FM-1.** Three tracks, BASS, LEAD and DRONE, into a chorus and the
TANK: a feedback reverb with the overdrive inside it, that you play with your hands.

[![Build firmware](https://github.com/voxmnemonic/iklwa-fm1/actions/workflows/build.yml/badge.svg)](https://github.com/voxmnemonic/iklwa-fm1/actions/workflows/build.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSING.md)

<img src="docs/screens/home.png" width="240" alt="HOME: She Who Weeps and the three tracks' filters"> <img src="docs/screens/grid_bass.png" width="240" alt="The grid, with BODY COUNT's bass line"> <img src="docs/screens/table.png" width="240" alt="LEAD's wavetables">

## Get it

| | |
|---|---|
| **Try it, no FM-1 needed** | [Run it in the FM-1 browser emulator](https://joakimeriksson.github.io/fm1-emu/?package=https://raw.githubusercontent.com/voxmnemonic/iklwa-fm1/iklwa-preview/IKLwA-FM1.fwsc&name=IKLwA&mhz=200) |
| **Download the firmware** | [IKLwA-FM1.fwsc](https://raw.githubusercontent.com/voxmnemonic/iklwa-fm1/iklwa-preview/IKLwA-FM1.fwsc), the latest preview build |
| **Learn to play it** | [How to play it](docs/HOW-TO-PLAY.md) |

> [!WARNING]
> **This is an early build.** An earlier one has been played on a real FM-1. Newer ones are tested on a PC and in the
> emulator first, so the preview may not have been on an FM-1 yet. Back up your FM-1 before you flash. Flashing custom
> firmware is at your own risk.

## What's in it

- **BASS:** three oscillators into a four-pole ladder filter, in the style of the Model D.
- **LEAD:** a wavetable synth. Ten tables, a path that scans them as the pattern plays, and a low, band, high, notch or peak filter.
- **DRONE:** four FM layers stacked in fifths, octaves or something worse, drifting and breathing.
- **The TANK:** chorus into a feedback reverb that you can overdrive, freeze, drown the whole mix in, or drag down by octaves.
- **Distortion on every track,** six kinds, and ducking that pumps on every beat or follows a drum machine's kick.
- **A sequencer:** 16 patterns of up to 64 steps, each with its own sound and effects that change with it. Each track has its own
  length, and there are ratchets, accents, pitch bends, a sound lock on any step, song mode and two LFOs a track.
- **18 built-in sounds,** six a track, and room to save your own.
- **Four stock projects** that need nothing else plugged in: FUNERAL TOLL (doom), BODY COUNT (heavy EBM), NO LIGHT (dark ambient) and
  THE DROWNED, which changes its whole sound with every pattern.

## Put it on an FM-1

IKLwA installs like any FM-1 firmware file, for example with [M-Flasher](https://jvitkauskas.github.io/m-apps/flasher/), a free
community flasher for Windows, macOS and Linux.

1. Connect the FM-1 with a USB **data** cable and switch it on. In M-Flasher, click **DOWNLOAD MODE**.
2. **Back up first:** **BACKUP FULL FLASH**, then **SAVE FULL BACKUP**. That file is your way back.
3. **FLASH FIRMWARE**, **CHOOSE FILE**, and pick `IKLwA-FM1.fwsc`. **REVIEW & FLASH**, then write. Don't unplug until it is done.
4. Unplug it, switch it off and on, and press **PLAY**.

CUdGEL's [install guide](https://github.com/voxmnemonic/CUdGEL/blob/main/docs/INSTALL.md) has the same steps in more detail, with
troubleshooting and how to go back to stock.

**Good to know**

- Nothing saves by itself. Press SAVE before you switch it off.
- Saves live where the stock firmware keeps its samples, so saving overwrites some of those. Your backup brings them back.
- Don't upload samples with M-VAVE's workbench while IKLwA is installed: that overwrites your saves.

## With a drum machine

IKLwA plays on its own, or follows any drum machine's clock over MIDI. It has a sibling,
[CUdGEL](https://github.com/voxmnemonic/CUdGEL), a separate drum firmware for a second FM-1 with the same buttons and pages.

## Help, and the code

Something wrong, or an idea? Open an [issue](https://github.com/voxmnemonic/iklwa-fm1/issues) and say which build you have and
what was on the screen. To build it yourself: [Building and testing](docs/BUILDING.md). What changed: [Changelog](CHANGELOG.md).

Copyright (C) 2026 Vox (VoXTECH), GPL-3.0-only with the FM1 SDK linking exception, on M-VAVE's
[fm1_open](https://github.com/M-VAVE/fm1_open). [What comes from where](LICENSING.md). Not affiliated with or endorsed by M-VAVE.
M-Flasher is by Julius Vitkauskas and the FM-1 emulator by Joakim Eriksson.
