# Native port pipeline

All builds from 0.2.0 on are native: EarthBound's own code is translated
ahead of time into C and compiled for the target (Wii U PowerPC, x86-64,
ARM64). Nothing interprets SNES instructions at runtime.


## Pipeline (runs on the user's PC inside the patcher)
1. **Verify ROM** (SHA-1).
2. **Rebuild from source**: `tools/native/build_ebsrc.sh` fills the ebsrc
   disassembly's data files from the ROM (`ebsrc_extract.py`), assembles all
   50 banks with ca65/ld65, and checks the result is byte-identical.
   Status: **done, matches**.
3. **Code map**: `codemap.py` reads the assembler's debug info and records
   every instruction, its address and operand width.
   Status: **done**: about 85,000 instructions in about 5,000 routines; 13
   computed jumps (jump tables) to resolve; operand widths known everywhere.
4. **Translate**: 65816 -> C, one C function per routine, flags and register
   widths handled statically. SPC700 sound driver -> C the same way.
   Status: **working**: 2,011 routines, 99.93% of instructions reached; the
   game boots, uploads its sound driver and runs its frame loop.
5. **Native hardware layer**: PPU renderer, DMA, HDMA, maths unit, timing
   (`native/runtime`). Status: **working**: title/attract frames match the
   original hardware's output and game RAM matches to within ~25 bytes
   (timing counters). Sound: the game's SPC700 sound driver is translated to C
   (`recomp_spc.py`, ~8,200 instructions) and runs on a native S-DSP
   (`dsp.c`): 8 voices, BRR, ADSR/GAIN, echo FIR, noise, pitch modulation. GX2 renderer for higher resolutions later. These are console chips, not game code, so they
   are written natively; this is where widescreen, resolution and 3D hook in.
6. **Compile** with the toolchain bundled in the patcher and package WUHB/WUP,
   Windows, Linux, Android.

## Why the translation happens on the user's PC
Translated code is derived from the game, so it never goes into the public
repository or CI artifacts. The repo holds only the tools.

## Verification
- Step 2 proves the code map is complete and correct (exact ROM match).
- During development the native build is checked frame by frame (RAM,
  picture, sound loudness) against the original hardware's behaviour; any
  difference is reported with the routine responsible.

## Translating without Python (0.4.19 and later)
`ebtranslate <rom.sfc> data/codemap.bin <out-dir>` (native/translator) does
steps 2-4 from the ROM alone: `data/codemap.bin` holds what the ebsrc debug
build provided (instruction addresses and lengths, entry labels; no game
bytes). The Python tools remain for developers and for regenerating the code
map (`tools/native/export_codemap.py`); `tools/native/check_translator.sh`
proves both translators agree byte for byte.

## Building the native Wii U app today (interim, until the patcher does it)
1. Install devkitPro (Windows installer, select Wii U), open "MSYS2 (devkitPro)".
2. `pacman -S --needed wiiu-dev wiiu-sdl2 wiiu-cmake cmake make`
3. Claude generates `native-gen/` from your ROM into your project folder.
4. In the project folder: `./build_wiiu_native.sh` -> `earthbound-enhanced.wuhb`
   and `modules/` (engine.elf, game.elf).

## The second page of goods (0.9.3)
common/eb_items.c (ei_flip) and frontend/inventory.c. The game keeps 14
goods per character (char_struct items at +35, equipment at +49 as 1-based
slot numbers). The second page lives outside the game's memory: flipping
swaps it with the 14 slots for all four characters. Goods that must stay
where the game sees them are pinned: equipped (their equipment numbers are
moved with them), not tradeable (key, story and timed goods: eb_items'
ei_tradeable) and teddy bears (item type 4, which UPDATE_PARTY_TEDDY_BEARS
looks for). Pinned goods come first on both pages; the rest swap. The game's
own code never sees a gap or a missing key item.
- Where: the pause menu with the commands or the goods list in focus
  (OPEN_WINDOW_TABLE at 7E88E4, CURRENT_FOCUS_WINDOW at 7E8958), never with
  an item's menu, Equip, PSI, a text window or a battle.
- Redrawing: after a flip the frontend presses B (the list closes), then A
  until the menu is back where the player was: the commands, the "Who?"
  choice, or the list (window 0x28's text end tells "Who?" from "Which?").
  Each A waits until the menu has been still for ten frames; it gives up
  after 200 frames or if a text window opens. The game builds the list
  itself. Logged as inputs, so replays match.
- 3D: a sprite pixel under a window (BG3) takes the sprite's own colour
  (g_v3_objc) on its billboard, not the window's.
- Saving: every frame the save RAM is compared with the last; a change to
  the slot being played is the game saving, and the second page as it is
  then is written next to the save (saves/goods-page<p>-slot<s>.bin) when
  the save file is. On the file screen a slot that changes to a copy of
  another gets that one's file; an erased slot loses it. Loading a save
  (the game entered from the file screen) reads it again, so a page turned
  and not saved is never kept. "replay: goods pages" and "replay: goods
  page flip" lines let tools/native/replay.py play a session back.
