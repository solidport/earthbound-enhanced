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
