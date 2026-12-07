#!/usr/bin/env python3
"""Export the code map as a small binary file with no ROM bytes in it.

The translator needs to know where EarthBound's instructions start, how long
each one is (that is how the accumulator/index widths are known), which
addresses are routine entry points (ebsrc's global labels) and a few named
routines. All of that comes from the ebsrc disassembly's debug build. This
file keeps exactly that and nothing else: addresses and lengths, no opcodes,
operands or data. With it, the translator needs only the player's ROM.

Usage: export_codemap.py <rom.sfc> <codemap.tsv> <earthbound.dbg> <out.bin>

Format (little endian):
  "EBCM" u16 version=1 u16 0
  u32 runs; per run: u32 first address (canonical), u32 count,
                     ceil(count/4) bytes of 2-bit (length-1), low bits first
  u32 labels; u32 address each (sorted)
  u32 symbols; per symbol: u8 name length, name, u32 address
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import recomp65 as rc

KEEP_SYMBOLS = ["RENDER_SPRITE_TO_OAM"]

def main():
    rom_path, cm_path, dbg_path, out = sys.argv[1:5]
    rom = open(rom_path, "rb").read()
    if len(rom) % 1024 == 512:
        rom = rom[512:]
    p = rc.Program.__new__(rc.Program)       # only the parts that read the map
    p.rom = rom
    p.insn = {}
    for line in open(cm_path):
        off, snes, mn, size, op = line.rstrip("\n").split("\t")
        a = rc.canon(int(snes, 16))
        p.insn[a] = (int(size),) + rc.OPS[int(op, 16)]
    p._fix_split_immediates()
    p.entries = set()
    p._scopes(dbg_path)                      # labels -> p.entries, names -> p.syms

    addrs = sorted(p.insn)
    runs = []
    for a in addrs:
        if runs and rc.canon(runs[-1][0] + sum(runs[-1][1])) == a and runs[-1][0] >> 16 == a >> 16:
            runs[-1][1].append(p.insn[a][0])
        else:
            runs.append([a, [p.insn[a][0]]])
    b = bytearray(b"EBCM" + struct.pack("<HH", 1, 0))
    b += struct.pack("<I", len(runs))
    for start, sizes in runs:
        b += struct.pack("<II", start, len(sizes))
        packed = bytearray((len(sizes) + 3) // 4)
        for i, s in enumerate(sizes):
            assert 1 <= s <= 4
            packed[i // 4] |= (s - 1) << (2 * (i % 4))
        b += packed
    labels = sorted(p.entries)
    b += struct.pack("<I", len(labels))
    for a in labels:
        b += struct.pack("<I", a)
    syms = [(n, p.syms[n]) for n in KEEP_SYMBOLS if n in p.syms]
    b += struct.pack("<I", len(syms))
    for n, a in syms:
        b += struct.pack("<B", len(n)) + n.encode() + struct.pack("<I", a)
    open(out, "wb").write(b)
    print("code map: %d instructions in %d runs, %d labels, %d symbols, %d bytes"
          % (len(addrs), len(runs), len(labels), len(syms), len(b)))

if __name__ == "__main__":
    main()
