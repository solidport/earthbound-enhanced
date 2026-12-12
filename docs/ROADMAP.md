# Roadmap

Rule zero: the original game must stay intact. Every enhancement is optional,
off in the original mode, and lives under Enhanced Mode.

**Versions.** Each milestone is its own point release: it starts the next
minor version (M4 3D view: 0.5.0), and the fixes and refinements that follow
it are patch releases (0.5.1, 0.5.2, ...). M5 (hardware engine) starts 0.6.0; M6 (3D camera on it) 0.7.0; M7 (online) 0.8.0.

| Milestone | Goal | Status |
|---|---|---|
| **M0** | Toolchain, CI, patcher, debug logging, Wii U diagnostics app (ROM + controllers) | done |
| **M1** | **Native** game runs 1:1 on Wii U and PC: translated game code, native PPU renderer, native audio, saves (see NATIVE.md) | done |
| **M2** | Enhanced Options: resolution/scaling/widescreen, filters, remapping, QoL toggles, auto-updater, New Game+ | done (New Game+ 0.4.24: offered after the credits; levels and stats, optionally gear and money (always, from 0.9.17); enemies x1.5 per cycle up to x3; from 0.7.4 up to x32 and levels past 99, up to 255, in New Game+). Earlier: engine/game split, automatic releases, menu, control remapping, native TV resolution (1080p), picture size incl. 16:9 stretch and true widescreen (overworld), smoothing, scanlines, ambient borders, volume, FPS counter done |
| **M2B** | **Self-building engine**: players only supply their `.sfc`; the game builds itself on first start and after updates (see SELF_BUILD.md) | done on Wii U (0.4.20, cached from 0.4.21) |
| **M2C** | Automatic launcher updates, built in (no plugin): the updater downloads the new launcher and a tiny helper into `update/`; on Exit/Restart and update the game opens the helper, which swaps the launcher (possible once the game is closed) and opens the game again. Hand-over test: tools/handover-test. Done in 0.4.22 without the helper: unmounting the running bundle (Aroma's loader) lets the game replace its own .wuhb | done |
| **M3** | Item Randomizer (Enhanced Mode, locked per profile; see RANDOMIZER.md) | done: chosen per save slot in the game's own new-game setup (0.4.24; 0.4.23 had profiles), layout applied to a copy of the ROM in memory. Save pages: L/R on the file screen, 8 pages of 3 slots |
| **M4** | 3D mode, first pass: a 2.5D picture drawn on the CPU over the same game state; third-person and first-person cameras | 0.5.0 to 0.5.11 (Camera, experimental): the map as a ground plane read from the world map in ROM, buildings and trees standing up from the collision map, characters as billboards turned to the camera, free-look third and first person, GamePad 2D and town map. Battles and story scenes stay 2D. About 40-45 fps on a Wii U, as the CPU draws it all. See VIEW3D.md |
| **M5** | **Wii U hardware engine** (0.6.0 to 0.6.8, done): the picture drawn by the Latte GPU and the sound played by the Wii U's audio DSP, each with an Enhanced Menu choice: **Hardware** or **CPU (exact, as today)**. Picture: a real 3D engine on GX2 (found at runtime like rumble, no plugin): depth buffer, perspective-correct textures, mipmaps (no shimmer or "blinds" in the distance, so buildings can be drawn much further away), full TV resolution, fog and shadows in shaders, the map's tiles kept on the GPU as textures; the 2D picture's scaling, filters and colours as shaders; the CPU freed for the game. Sound: each of the 8 SNES voices played by its own AX voice on the DSP (samples converted from BRR as the game loads them, pitch and volume per voice); what the DSP cannot do (the SNES's sample smoothing, pitch modulation, echo) stays on the CPU, so Hardware may sound slightly different and CPU stays the default. Both keep sound and picture in sync. See HARDWARE.md. As built: the echo is played by extra AX voices (the auxiliary-bus callback would run on another core) | done |
| **M6** | 3D camera, rebuilt on the hardware engine (0.7.0): third and first person drawn by the GPU at 60 fps, long-range buildings, street signs and lamp posts standing up, vehicles and people as proper billboards; the battle swirl played over the 3D view (0.7.0); a steady 60 in the densest areas | done (0.7.0 to 0.7.4): GPU 3D at 60 fps with the indoor cost cut 3-5x (0.7.2), DSP sound by default (0.7.2), story scenes and every battle swirl in 3D (0.7.3); also New Game+ to x32 and levels to 255 (0.7.4) |
| **M7** | Online Mode: host/join, LAN, direct connect, Diablo II style (see ONLINE.md) | in progress: 0.8.0 (preview) network games, other players on the map in 2D and 3D, name tags, chat; 0.9.x internet games, trading, chat news; 0.9.12 boss rematches; then shared world progress |
| **M8** | PC version (Windows, Linux): the self-building engine on PC | done: Windows x64 and Linux x64 play the game, online included (0.9.9: on the internet game list too); Windows x86 and ARM64 ZIPs carry the tools |
| **M9** | Android version | planned |
| **M10** | Raised ground in 3D (bonus): the map's oblique art fakes height, so cliff tops, hills and ledges sit at ground level in 3D (things on top look flat). Work out each raised area's height from its cliff faces, raise it with everyone and everything on it, and make ramps and stairs slopes. Checked against the 2D map with the map checker | planned |

## Patcher (Windows)
Patching happens only on the PC; the Wii U just installs and plays.
The patcher verifies your ROM, converts it into a data pack, then combines that
with the prebuilt engine for each platform you tick:
- **Wii U**: `.wuhb` (copy to SD; runs under Aroma)
- **Windows**: ready-to-run folder
- **Linux**: ready-to-run folder / AppImage
- **Android**: `.apk`
Engine downloads come from GitHub Releases; game data comes only from your ROM.

## Architecture
- **Game logic** is EarthBound's own code translated ahead of time to C
  (static recompilation guided by the ebsrc disassembly) and compiled
  natively. No emulation in shipped builds.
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

## Enhanced Options menu
Open it at any time with the **left stick button**, or **- and +** (Select and
Start) together; on PC, **F1** or **Esc**. The game pauses while it is open.
It is drawn in EarthBound's own font (read from your ROM) and window style.
Settings are saved to `settings.ini` in the app folder when the menu closes.

## Versioning
Until 1.0.0, every build bumps only the last number (0.4.2, 0.4.3, ...).

## Widescreen (16:9)
"16:9 Widescreen" draws 42 extra columns on each side (340x224) instead of
stretching. On the overworld the extra columns are filled from the map blocks
the game already keeps loaded around the camera (see native/runtime/widescreen.c),
so you really see more of the world. In battles the animated background (BG1/BG2, seamless 256x256 loops) continues into the sides; enemies, text and HP/PP boxes stay centred. The renderer reads those tiles directly from the map data; the game's VRAM is never written. Text windows stay where they were. Other
screens (title, menus, battles, cut scenes) stay 4:3 in the middle until each
is checked; the log lists every screen type seen ("widescreen: screen mode ...").

## Control remapping
Enhanced Options > Controls. Pick a game button (A, B, X, Y, L, R, Start,
Select), press A, then press the controller button you want for it (5 seconds
to choose, otherwise nothing changes). Each controller button does one job, so
assigning it takes it away from whatever had it. The D-pad, HOME and the right
stick (the menu button) stay fixed, and the menu itself always answers to the
controller's own A, B and +, so it can never be locked out. "Left stick walks"
and "Reset to default" are on the same page. Saved in settings.ini (bind_*).
