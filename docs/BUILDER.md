# One-click builder (milestone M2B)

## Why players need it
Releases can't contain EarthBound's code, so `modules/game.elf` (the game's
code translated to C and compiled for the Wii U) has to be made on the
player's own machine from their own ROM. Today that takes devkitPro, Python
and the scripts in `tools/native`: fine for developers, too much for players.
`ebpatch` only verifies the ROM and copies files.

The builder makes it: **drop in your `.sfc`, pick your SD card, done.**

## What it does
1. Verify the ROM (EarthBound USA, SHA-1; copier headers removed).
2. Translate the game code (`tools/native`: recomp65.py, recomp_spc.py).
3. Compile and link it into `game.elf` for the engine interface (ABI) of the
   release it is building for.
4. Write the SD card folder: launcher, engine, certificates (downloaded from
   the latest release or taken from a Wii U ZIP next to it), `game.elf`, the
   ROM copy; keep existing saves and settings.
5. Say what to do next ("put the SD card in the Wii U and open EarthBound
   Enhanced").

Run again only when the game tells you an update needs the game code rebuilt.

## How it ships
One ZIP per PC platform (Windows x64 / ARM64, Linux x64), next to the others
in each release, containing:
- `EarthBound-Enhanced-Builder` (console app with drag-and-drop; a small
  window later),
- the translators, frozen into the app (no Python install needed),
- a trimmed PowerPC cross compiler (devkitPPC's `powerpc-eabi-gcc` and
  binutils, only what's needed; GPL, with its source linked in the ZIP),
- the engine's runtime headers for that release.
Expected size: 60-90 MB unpacked. Build time: a few minutes.

No game code or ROM data is in the ZIP; everything game-specific is made on
the player's machine and stays there.

## Steps
- [ ] Make the build reproducible without CMake (a single script the builder
      runs; CMake stays for developers)
- [ ] Freeze the translators (PyInstaller, or port the hot paths to C)
- [ ] Package a minimal devkitPPC per host (Windows x64/ARM64, Linux) in CI
- [ ] Builder app: ROM check, progress, SD card detection (reuse ebpatch)
- [ ] Release workflow: Builder ZIPs per platform
- [ ] Test on a clean Windows PC with nothing installed

## Later
Building on the console itself (translate on first start, no PC at all) is
possible in principle but is a much bigger project; it can follow once the
builder works.
