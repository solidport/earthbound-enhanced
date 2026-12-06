# Roadmap

Rule zero: the original game must stay intact. Every enhancement is optional,
off in the original mode, and lives under Enhanced Mode.

| Milestone | Goal | Status |
|---|---|---|
| **M0** | Toolchain, CI, patcher, debug logging, Wii U diagnostics app (ROM + controllers) | in progress |
| **M1** | Full game runs 1:1 on Wii U and PC: CPU core, PPU renderer, SPC700 audio, saves | planned |
| **M2** | Enhanced Options: resolution/scaling/widescreen, filters, remapping, QoL toggles, auto-updater, New Game+ | planned |
| **M3** | Randomiser (Enhanced Mode) | planned |
| **M4** | 3D mode: 2.5D renderer over the same game state; top-down, third-person, first-person cameras | planned |
| **M5** | Online Mode, PokeMMO style (see ONLINE.md) | planned |
| **M6** | WUP packaging, Linux and Android builds | planned |

## Architecture
- **Game logic** runs unmodified 65816 code: interpreter core first, then a
  static recompilation guided by the ebsrc disassembly.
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
