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
| A | Translator to C, run on PC, output identical to today's | **done in 0.4.19**: `ebtranslate` + `data/codemap.bin`; no Python, ebsrc or assembler |
| B | Wii U: PowerPC generator, build on start-up | **done in 0.4.20** (launcher 6): Wii U needs only the ROM; 1.65 s on a real Wii U, saved to `cache/` and reused from 0.4.21 |
| C | PC game build (Windows/Linux) with x86-64/ARM64 generator | **x86-64 done**: Windows x64 + Linux x64 game finds the ROM in `rom/` and builds at every start (~0.1 s, nothing saved: addresses change each run). x86 / ARM64 need their own back ends (M9) |
| D | Android (ARM64) | Android needs only the ROM (milestone M9) |
| E | Remove the PC build path for players (developers keep CMake) | |

### Phase A (done)
- `native/translator/`: the 65816 and SPC700 translators in C (library + the
  `ebtranslate` command). Output is byte-identical to the Python translators
  (`tools/native/check_translator.sh`), about 70x faster (0.1 s).
- `data/codemap.bin`: instruction addresses/lengths and entry labels from
  ebsrc, no game bytes; the only input besides the ROM.
- Release PC ZIPs contain `ebtranslate` and `codemap.bin`; the Wii U build
  script translates automatically from `rom/`.

### Phase B (done in 0.4.20: the Wii U builds its own code)
Verified on a PC: the PowerPC code, run in a small PowerPC simulator
(native/test/ppcsim.c), and the x86-64 code both match the GCC-compiled game
exactly (RAM, picture, sound) for 8000 frames of play
(tools/native/check_machine_code.sh). As built:
The translator already decides everything per instruction (what it does,
where control goes, which routine is called). Phase B swaps the C text it
writes for machine code:
1. **Helpers.** Every C snippet the translator emits today (op_lda(ea),
   alu_adc16(v), push16(v), SHADOW_PUSH...) becomes a call to a small engine
   function with the operand in registers (`li r3, operand; bl h_lda_abs`).
   The engine is compiled by GCC as now, so the 65816 semantics stay in one
   tested place.
2. **Control flow natively.** Branches become PowerPC branches on cpu.P
   tested in registers; routine calls become `bl f_xxxxxx`; the g_ret checks
   and returns become compare-and-branch to the routine's epilogue.
3. **Layout.** Routines are laid out in the codegen area (32 MB, plenty);
   addresses of routines and helpers are known before writing, so no
   relocation step. The function table (g_functions) is filled the same way.
4. **Cache.** Written to `cache/game-<rom sha1>-<translator version>.bin` on
   the SD card and loaded like game.elf today.
5. **Proof first on PC.** The same emitter with an x86-64 back end runs in
   the PC test harness, where every frame's RAM can be compared with the
   compiled C version before anything runs on the console.

Things to measure in phase B: build time on the Wii U, speed of the
generated code compared with today's compiled game.elf (EarthBound needs
60 fps), memory use during the build.

Until phase B ships, players still build `game.elf` on a PC
(docs/NATIVE.md).
