# EarthBound Enhanced

An unofficial **native port** of EarthBound (SNES) for the Wii U (Aroma), with
an optional Enhanced Mode. EarthBound's own code is translated to C and
compiled for the console: no emulator. PC, Linux and Android builds follow.

**This repository and its releases contain no game data or game code.** You
need your own EarthBound (USA) ROM (SHA-1
`d67a8ef36ef616bc39306aa1b486e1bd3047815a`). The game code is built from it
on your PC and stays there. Not affiliated with Nintendo, APE or HAL
Laboratory. Not for sale.

## Features
- Plays the original game 1:1 at 60 fps with native sound and saves.
- **Enhanced Options** (right stick button, or **-** and **+** together):
  - Display: native TV resolution (1080p), 4:3, pixel perfect, square pixels,
    16:9 stretch and **true 16:9 widescreen** (more of the world on the
    overworld and in battles), smoothing (off / sharp / soft), scanlines,
    ambient side borders
  - Sound: volume
  - Controls: remap every game button, left stick on/off
  - Interface: FPS counter
  - Updates: check for and install new versions from GitHub Releases
  - Advanced: save logs to the SD card (kept under 4 MB)
  - Back to the game (top), Restart game and Exit game (bottom, each with an
    "Are you sure?" prompt)
- Each release has one ZIP per platform (Wii U, Windows x64 / x86 / ARM64,
  Linux x64); the Wii U one unzips onto the SD card.
- A crash shows where it happened instead of freezing (Wii U).

Planned: randomizer, New Game+, 3D view modes, online co-op with a live
server browser. See [docs/ROADMAP.md](docs/ROADMAP.md).

## How it fits together (Wii U)
```
SD:/wiiu/apps/earthbound-enhanced/
  earthbound-enhanced.wuhb   launcher (from Releases)
  modules/engine.elf         engine: menus, graphics, sound... (from Releases; the updater replaces it)
  cacert.pem                 certificates for secure downloads (from Releases)
  modules/game.elf           game code, built from YOUR ROM on your PC
  rom/earthbound.sfc         your ROM (verified copy)
  saves/  logs/  settings.ini
```
The launcher loads both modules at start-up. Updating the engine never
touches your game code or saves.

### What you need to provide
The ROM alone is not enough yet: the game code (`modules/game.elf`) is
translated from your ROM and compiled **on your PC** (it can't be published),
which today needs devkitPro. The translation step itself is now a single
small program, `ebtranslate` (in the Windows/Linux ZIPs, with `codemap.bin`):
no Python or disassembly sources needed ([docs/NATIVE.md](docs/NATIVE.md)). The `ebpatch` tool in the Windows/Linux
ZIPs verifies your ROM and copies it and the app to the SD card.
**Self-building engine (M2B):** from 0.4.20 with launcher 6, the Wii U makes
the game code from your `.sfc` itself at start-up (about a second), so you only
need to supply the ROM; no PC build. PC and Android follow; see
[docs/SELF_BUILD.md](docs/SELF_BUILD.md).

### Updating
The in-game updater replaces the engine, which is almost everything. After an
update installs, choose **Restart and update** (launcher 4 and later) or
**Exit and update** and open the game again (launcher 3).

The launcher (`earthbound-enhanced.wuhb`) is not updated in game: the Wii U
doesn't let a running app replace its own file. It rarely changes, and engines
keep working on older launchers (back to launcher 3). When a newer one exists
the Updates page says so; copying it from the Wii U ZIP is optional. Launcher 5
lets engines reach system functions themselves, so it should be the last one
most players ever copy. Fully automatic launcher updates (via a small Aroma
plugin) are milestone M2C.

## Status
| Milestone | |
|---|---|
| M0 Repo, CI, patcher, logging, controller test | done |
| M1 Native game, sound, saves on Wii U | done |
| M2 Enhanced Options, widescreen, remapping, updater, NG+ | in progress |
| **M2B Self-building engine: supply your .sfc, the game does the rest** | **next** ([docs/SELF_BUILD.md](docs/SELF_BUILD.md)) |
| M2C Automatic launcher updates (Aroma plugin) | planned |
| M3 Randomizer | data layer done |
| M4 3D view modes | planned |
| M5 Online co-op | designed ([docs/ONLINE.md](docs/ONLINE.md)) |
| M6 WUP, PC/Linux game, Android | planned |

Changes per version: [CHANGELOG.md](CHANGELOG.md).

## Building (developers)
- **Wii U**: devkitPro with `wiiu-dev`, `wiiu-sdl2`, `wiiu-cmake`.
  - Launcher + engine (what Releases ship):
    `cmake -S . -B build-wiiu -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake && cmake --build build-wiiu`
  - Game module: generate the game code from your ROM with `tools/native`
    (see [docs/NATIVE.md](docs/NATIVE.md)), then add `-DEB_NATIVE_GEN=<dir>`.
- **Host tools and tests**: `cmake -S . -B build && cmake --build build && ctest --test-dir build`
- **Releases**: bump `common/version.h`, add a `CHANGELOG.md` section, then run
  the `release` workflow (Actions tab) or push a tag `vX.Y.Z`. It publishes one
  ZIP and one version file (`EarthBound-Enhanced-<Platform>.json`) per platform.

## Layout
```
frontend/        engine front end: video, audio, input, Enhanced Options
native/runtime/  native hardware layer: CPU helpers, picture, sound chip, widescreen
wiiu/launcher/   Wii U launcher and module loader
native/translator/ ebtranslate: the game's code -> C from your ROM + data/codemap.bin
tools/native/    developer tools (Python translators, code map export)
data/            codemap.bin (instruction addresses and lengths; no game bytes)
tools/patcher/   ebpatch: verify ROM, prepare the SD card
common/          shared code (SHA-1, ROM identification, randomizer, version)
docs/            roadmap, native port, online design, testing guide
```

## Credits
- ebsrc disassembly by Herringway and contributors
- wut / devkitPro, Aroma by Maschell, SDL2 Wii U port
