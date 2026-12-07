# Roadmap

Rule zero: the original game must stay intact. Every enhancement is optional,
off in the original mode, and lives under Enhanced Mode.

| Milestone | Goal | Status |
|---|---|---|
| **M0** | Toolchain, CI, patcher, debug logging, Wii U diagnostics app (ROM + controllers) | done |
| **M1** | Full game runs 1:1 on Wii U and PC: CPU core, PPU renderer, SPC700 audio, saves | in progress: playable build 0.1.0 |
| **M2** | Enhanced Options: resolution/scaling/widescreen, filters, remapping, QoL toggles, auto-updater, New Game+ | planned |
| **M3** | Item Randomizer (Enhanced Mode, locked per profile; see RANDOMIZER.md) | data layer done, UI with menus |
| **M4** | 3D mode: 2.5D renderer over the same game state; top-down, third-person, first-person cameras | planned |
| **M5** | Online Mode: host/join, LAN, direct connect, Diablo II style (see ONLINE.md) | planned |
| **M6** | Patcher builds every platform; WUP for WUP Installer GX2; Linux and Android | planned |

## Patcher (Windows)
Patching happens only on the PC; the Wii U just installs and plays.
The patcher verifies your ROM, converts it into a data pack, then combines that
with the prebuilt engine for each platform you tick:
- **Wii U**: `.wuhb` (copy to SD) and **WUP** folder for WUP Installer GX2
- **Windows**: ready-to-run folder
- **Linux**: ready-to-run folder / AppImage
- **Android**: `.apk`
Engine downloads come from GitHub Releases; game data comes only from your ROM.

WUP note: building a WUP (NUSPacker-style) requires the Wii U common key,
which cannot be shipped. The patcher will ask you to supply it once from your
own console (it is stored locally). Installing WUPs needs Aroma's signature
patches, which Aroma provides.

## Architecture
- **Game logic** runs unmodified 65816 code: M1 uses the Snes9x core
  (git submodule, non-commercial licence) behind `core/ebcore.h`; a static
  recompilation guided by the ebsrc disassembly can replace it later.
- **Renderers** read game state (maps, sprites, camera) from RAM using ebsrc's
  symbol names. 2D = original look; 3D = extruded tiles + billboard sprites.
- **Platform layer**: wut on Wii U, SDL2 on PC/Linux/Android.
- **Data**: extracted from the user's ROM by `ebpatch`; never in the repo.

## Known risks
- 3D: EarthBound's maps are painted at an oblique angle, so automatic heights
  will be rough; first-person needs hand-tuned height maps.
- New Game+: key items and story flags must be cleared to avoid soft-locks.
- Controllers: non-Nintendo USB/Bluetooth pads need Aroma's HID-to-VPAD plugin.
- Takedowns: keep the repo free of ROM data, logos and box art.
