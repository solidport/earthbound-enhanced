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
6. **Compile** with the toolchain bundled in the patcher and package the WUHB,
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

## The second page of goods (0.9.3; a bag from 0.9.5)
common/eb_items.c (ei_bag_*) and frontend/inventory.c. The game keeps 14
goods per character (char_struct items at +35, equipment at +49 as 1-based
slot numbers). Page 1 is those 14 slots, as the game always has them:
everything equipped, key, story and timed goods (eb_items' ei_tradeable)
and teddy bears (item type 4, which UPDATE_PARTY_TEDDY_BEARS looks for).
Page 2 lives outside the game's memory and holds only goods that may go
(not ei_pinned). It is shown only while the pause menu's Goods is open:
then the 14 slots hold page 2 alone, page 1 is held aside and the
equipment numbers are set to none (and kept); so no good is ever listed
twice and the game never sees equipment it cannot find. When Goods shuts
(the commands or no menu, no message, for four frames) page 1 is back.
- Hooks (hooks.h, recomp65.c find_goods_hooks; ei_bag_hook): CC_1D_03 (is
  there room?) answers yes when page 1 is full but page 2 has room and a
  good that may go (for anyone, 0xFF: the first in party order with room on
  page 1 or in the bag, so each one's two pages fill before the next one's);
  CC_1D_00 and CC_1D_0E, before giving a good to someone
  whose page 1 is full, move their last good that may go to page 2 (the new
  good then lands in page 1 as ever, so CC_1D_0E's slot and a shop's "equip
  it now" are right); OVERWORLD_USE_ITEM, with page 2 shown, first brings
  the good to page 1 (a free slot, or swapping places with page 1's last
  good that may go) and changes the slot it is given. Nothing happens while
  page 2 is shown, except the last. Each place is checked against the USA
  ROM's bytes when the game is built.
- Give from page 2: the pause menu's Give (C13xxx, TRANSFER at C22A3A)
  moves the good between the 14 slots, which then hold page 2. A frame
  later the frontend (inventory.c given_check, ei_bag_given) sees one
  page 2 a good shorter and another one longer (or the same one with the
  good moved last: to oneself) with page 1 untouched, and moves the good on
  to the receiver's page 1 held aside, after its last good, if it has room.
- Where: the pause menu's Goods (the list, or the choice of whose) in focus
  (OPEN_WINDOW_TABLE at 7E88E4, CURRENT_FOCUS_WINDOW at 7E8958), never with
  an item's menu, a text window or a battle.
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
  and not saved is never kept. A file kept by 0.9.3 or 0.9.4 with page 2
  shown (pinned goods on both) is turned back to page 1 the old way when
  its save is loaded. "replay: goods pages", "replay: goods page flip" and
  "replay: goods back to page 1" lines let tools/native/replay.py play a
  session back; the hooks run in the test player too.
