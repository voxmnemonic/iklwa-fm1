# Licensing

IKLwA, made from CUdGEL, is free software under the **GNU General Public License, version 3
only, with the FM1 SDK linking exception** (`GPL-3.0-only WITH
GPL-3.0-linking-exception`), the same terms as the M-VAVE fm1_open project it
is built on. The full text and the exception are in [LICENSE.md](LICENSE.md).
If you distribute it, or firmware made from it, give your recipients its
complete corresponding source under the same terms.

The TANK is a fixed-point rewrite of MAW, from Vox's own Katabasis plugin (MIT,
Copyright (c) 2026 Vox).

## Copyright

| What | Copyright | Licence |
| --- | --- | --- |
| This firmware's own code and docs: `engine/`, `ui/`, `firmware/`, `host/`, `web/`, `tools/`, `docs/`, the README and changelog | Copyright (C) 2026 Vox (VoXTECH) | GPL-3.0-only WITH the FM1 SDK linking exception |
| fm1_open, the application code it builds on. Not in this repository: `tools/assemble_firmware.sh` downloads it at a fixed commit and changes it there: `app/screen.c` is replaced, `app/board/audio.c`, `app/midi_router.c`, `app/transfer.c`, `app/project.c`, `app/version.h`, `sdk/Build.ps1` and `sdk/manifest.json` are patched, and the factory voice bank (`app/fm_factory.c`, `app/fm_factory.inc`) is cut to one voice | Copyright (C) 2026 珠海笙科智能科技有限公司 (M-VAVE) | GPL-3.0-only WITH the FM1 SDK linking exception ([LICENSE.md](LICENSE.md)) |
| The FM1 binary SDK (sound engine library, boot and update files) that every build links with | M-VAVE and its suppliers | Their own terms, in fm1_open's `THIRD_PARTY.md`, which ships with every release. This repository does not include or redistribute the SDK source |

[LICENSE.md](LICENSE.md) is fm1_open's licence file, kept word for word as its
terms require. Its copyright line names M-VAVE because it is M-VAVE's file;
this firmware's own copyright is the line in the table above.

## Trademarks

"M-VAVE" and "FM-1" are trademarks of their owners. This is independent
firmware by Vox. It is not made, endorsed or supported by M-VAVE. M-Flasher
(Julius Vitkauskas) and the FM-1 emulator (Joakim Eriksson) are separate
projects.
