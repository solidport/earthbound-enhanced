# Self-building engine (milestone M2B)

Goal: the PokeMMO experience. Players install the app, put their own
`.sfc` in the folder, and play. Everything else, including updates, is
automatic, on every platform (Wii U, Windows, Linux, Android).

## Why a build step exists at all
EarthBound's own code is translated to native code. That translated code is
derived from the ROM, so it can never be in the repository, in Releases or on
a server. It must be made on the player's own device from the player's own
ROM. (PokeMMO doesn't have this problem because its game logic is its own
code; it only reads data from the ROM.)

Not chosen: an online build service (upload ROM, download game code). It would
receive copyrighted ROMs and hand out code derived from them, costs money to
run, and goes down with the server. GitHub Actions can't be used for it either.

## The player's experience
1. Install: unzip onto the SD card (Wii U) / unzip or install (PC, Android).
2. Put the `.sfc` in the app folder (or pick it when asked on PC/Android).
3. First start: "Preparing EarthBound for this version... (one time)" with a
   progress bar.
4. Play.
5. Updates arrive through the in-game updater. If a new version changes the
   translator, the game rebuilds by itself at the next start (same screen).
   No PC, no patcher.

## How it works
- **Translator in the engine.** `tools/native` (recomp65.py, recomp_spc.py,
  codemap) is ported to C and becomes part of the engine. It reads the ROM and
  produces an intermediate form of the game code.
- **Code generators per CPU.**
  - Wii U: PowerPC machine code written straight into the codegen area
    (the launcher's module loader already places code there).
  - Windows / Linux / Android: x86-64 and ARM64 back ends (own generator, or
    TinyCC compiling the translated C on the device).
- **Cache.** The result is saved (`cache/game-<rom hash>-<translator
  version>.bin`) so it is built once per version, not every start.
- **Updates.** The engine ships the translator; a translator change simply
  invalidates the cache. "Needs a rebuild on your PC" goes away.
- **Safety.** If a build fails, the previous cache (and engine.old) stay in
  use and the log says why.

## Phases
| Phase | What | Result |
|---|---|---|
| A | Translator to C, run on PC, output identical to today's | same game.elf, no Python |
| B | Wii U: PowerPC generator + cache, build on first start | **Wii U needs only the ROM** |
| C | PC game build (Windows/Linux) with x86-64/ARM64 generator | PC needs only the ROM |
| D | Android (ARM64) | Android needs only the ROM |
| E | Remove the PC build path for players (developers keep CMake) | |

Things to measure in phase B: build time on the Wii U, speed of the
generated code compared with today's compiled game.elf (EarthBound needs
60 fps), memory use during the build.

Until phase B ships, players still build `game.elf` on a PC
(docs/NATIVE.md).
