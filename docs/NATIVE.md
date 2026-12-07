# Native port pipeline

All builds from 0.2.0 on are native: EarthBound's own code is translated
ahead of time into C and compiled for the target (Wii U PowerPC, x86-64,
ARM64). Nothing interprets SNES instructions at runtime.

The 0.1.0 Snes9x build is kept on the `poc-snes9x` branch as the internal
proof of concept and fallback. On `main`, Snes9x is only a development-time
reference used to compare the native port frame by frame (`coretest`); it is
never part of a shipped build.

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
   Status: next.
5. **Native hardware layer**: PPU renderer (GX2 on Wii U, GPU on PC), DMA,
   S-DSP audio mixer, timing. These are console chips, not game code, so they
   are written natively; this is where widescreen, resolution and 3D hook in.
6. **Compile** with the toolchain bundled in the patcher and package WUHB/WUP,
   Windows, Linux, Android.

## Why the translation happens on the user's PC
Translated code is derived from the game, so it never goes into the public
repository or CI artifacts. The repo holds only the tools.

## Verification
- Step 2 proves the code map is complete and correct (exact ROM match).
- During development the native build and the reference core run side by
  side; any difference in RAM, picture or save data is reported with the
  routine responsible.
