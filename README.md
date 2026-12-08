# EarthBound Enhanced

An unofficial **native port of EarthBound (SNES)**, with an optional Enhanced
Mode. EarthBound's own code is translated into native code from your ROM: no
emulator. The **Wii U** (Aroma) is the primary platform; Windows, Linux and
Android versions follow.

**This repository and its releases contain no game data or game code.** You
need your own EarthBound (USA) ROM. Not affiliated with Nintendo, APE or HAL
Laboratory. Not for sale.

## Install (Wii U)
You need a Wii U with [Aroma](https://aroma.foryour.cafe/) and an SD card.

1. Download **`EarthBound-Enhanced-<version>-WiiU.zip`** from
   [Releases](https://github.com/solidport/earthbound-enhanced/releases/latest).
2. Unzip it onto the **root of your SD card** (it creates
   `wiiu/apps/earthbound-enhanced/`).
3. Copy your EarthBound (USA) ROM to
   `wiiu/apps/earthbound-enhanced/rom/earthbound.sfc`
   (with or without a copier header; SHA-1 without header
   `d67a8ef36ef616bc39306aa1b486e1bd3047815a`).
4. Put the SD card in the Wii U and open **EarthBound Enhanced** from the
   Wii U Menu.

The first time (and after an update), the game shows **"Preparing
EarthBound..."** for about two seconds while it makes its code from your ROM.
It saves the result on the SD card, so later starts are quicker.

## Install (Windows / Linux PC)
**Windows x64** and **Linux x64**:

1. Download **`EarthBound-Enhanced-<version>-Windows-x64.zip`** (or
   `-Linux-x64.zip`) from Releases and unzip it into a folder.
2. Copy your EarthBound (USA) ROM into its **`rom`** folder (any name ending
   in `.sfc`).
3. Start **EarthBound Enhanced** (`EarthBound Enhanced.exe`, or
   `./earthbound-enhanced` on Linux; Linux needs SDL2, e.g.
   `sudo apt install libsdl2-2.0-0`).

That's it: the game makes its code from your ROM by itself at every start
(about a tenth of a second on a PC). Saves, settings and logs stay in that
folder. If the ROM is missing or not EarthBound (USA), the game says so.

**Windows x86 and ARM64** ZIPs hold the tools only for now (`ebpatch` checks
your ROM and copies it to a Wii U SD card); the game for those PCs needs its
own code builder and follows (milestone M7).

## Updating
- The game checks for a new version when it starts (you can turn this off)
  and tells you when one is ready.
- Open **Enhanced Options > Updates > Download and install**, then choose
  **Restart and update** (or **Exit and update** and open the game again).
- Your saves and settings are kept.
- New launchers (`earthbound-enhanced.wuhb`) install themselves too: they are
  put in place when the game closes (from 0.4.22 with launcher 5 or later).
  Older setups: copy the launcher from the latest Wii U ZIP once.

## Features
- Plays the original game 1:1 at 60 fps with native sound and saves.
- **Enhanced Options** (right stick button, or **-** and **+** together):
  - Back to the game
  - Display: native TV resolution (1080p), 4:3, pixel perfect, square pixels,
    16:9 stretch and **true 16:9 widescreen** (more of the world on the
    overworld and in battles), smoothing (off / sharp / soft), scanlines,
    ambient side borders
  - Sound: volume
  - Controls: remap every game button, left stick on/off
  - Interface: FPS counter
  - Profiles and randomizer: separate save sets; create an **Item
    Randomizer** profile (Shuffle, Balanced or Chaos; gift boxes, shops and
    enemy drops; a shareable seed like `3FBV-FQFQ`). Its settings lock when
    it is created, key items never move, and the original game stays as it
    was in the "Original game" profile
  - Updates: check for and install new versions
  - Advanced: save logs to the SD card (kept under 4 MB)
  - Restart game and Exit game (each asks "Are you sure?")
- A crash shows where it happened instead of freezing.
- Releases: one ZIP per platform (Wii U, Windows x64 / x86 / ARM64, Linux
  x64), each with a `rom` folder for your ROM. Windows x64 and Linux x64
  include the PC game; every PC ZIP has the tools (`ebpatch`, `ebtranslate`).

Planned: New Game+, 3D view modes, online co-op with a live
server browser. See [docs/ROADMAP.md](docs/ROADMAP.md).

## On the SD card
```
SD:/wiiu/apps/earthbound-enhanced/
  earthbound-enhanced.wuhb   the app (launcher)
  modules/engine.elf         engine: menus, graphics, sound (the updater replaces it)
  cacert.pem                 certificates for secure downloads
  rom/earthbound.sfc         your ROM
  cache/game-code.bin        game code made from your ROM (made again when needed)
  saves/  logs/  settings.ini  profiles.ini (randomizer profiles; each has its own saves/rando-*.srm)
```

## Problems?
- `logs/latest.log` (and earlier `logs/session-*.log`) say what happened.
- If the game crashes, it shows a screen with where it happened: a photo of
  it helps.
- Open an issue on GitHub with the log attached.

## Status
| Milestone | |
|---|---|
| M0 Repo, CI, patcher, logging, controller test | done |
| M1 Native game, sound, saves on Wii U | done |
| M2 Enhanced Options, widescreen, remapping, updater, NG+ | in progress |
| M2B Self-building engine: supply your .sfc, the game does the rest | done on Wii U (0.4.20) ([docs/SELF_BUILD.md](docs/SELF_BUILD.md)) |
| M2C Automatic launcher updates (built in, no plugin) | done (0.4.22) |
| M3 Item Randomizer: profiles with locked settings ([docs/RANDOMIZER.md](docs/RANDOMIZER.md)) | done (0.4.23) |
| M4 3D view modes | planned |
| M5 Online co-op | designed ([docs/ONLINE.md](docs/ONLINE.md)) |
| M6 WUP installer | planned |
| M7 PC and Android versions | Windows x64 + Linux x64 game built (untested on real PCs yet); x86, ARM64, Android planned |

Changes per version: [CHANGELOG.md](CHANGELOG.md).

## Building (developers)
- **Wii U**: devkitPro with `wiiu-dev`, `wiiu-sdl2`, `wiiu-cmake`.
  - Launcher + engine (what Releases ship):
    `cmake -S . -B build-wiiu -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake && cmake --build build-wiiu`
  - Optional: a `game.elf` compiled on a PC (`ebtranslate` + `-DEB_NATIVE_GEN=<dir>`,
    see [docs/NATIVE.md](docs/NATIVE.md)); players don't need it.
  - Machine-code check: `tools/native/check_machine_code.sh <rom>`.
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
tools/patcher/   ebpatch: verify a ROM and prepare an SD card
common/          shared code (SHA-1, ROM identification, randomizer, version)
docs/            roadmap, native port, online design, testing guide
```

## Credits
- ebsrc disassembly by Herringway and contributors
- wut / devkitPro, Aroma by Maschell, SDL2 Wii U port
