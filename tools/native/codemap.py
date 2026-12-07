#!/usr/bin/env python3
"""Build a code map from an ebsrc debug build (ld65 --dbgfile, ca65 -g).

For every 65816 instruction in the game it records the ROM address, the
mnemonic and the encoded length. The length of an immediate operand tells us
the accumulator/index width (M/X flags) at that point, which is what makes
65816 code safe to translate ahead of time.

Usage: codemap.py <ebsrc-dir> <earthbound.dbg> <rom.sfc> <out.tsv>
Prints statistics only; the map itself stays on the local machine.
"""
import os, re, sys
from collections import Counter

MNEMONICS = set("""ADC AND ASL BCC BCS BEQ BIT BMI BNE BPL BRA BRK BRL BVC BVS CLC CLD CLI CLV
CMP COP CPX CPY DEC DEX DEY EOR INC INX INY JML JMP JSL JSR LDA LDX LDY LSR MVN MVP NOP
ORA PEA PEI PER PHA PHB PHD PHK PHP PHX PHY PLA PLB PLD PLP PLX PLY REP ROL ROR RTI RTL
RTS SBC SEC SED SEI SEP STA STP STX STY STZ TAX TAY TCD TCS TDC TRB TSB TSC TSX TXA TXS
TXY TYA TYX WAI WDM XBA XCE""".split())

def parse(path):
    recs = {"file": {}, "line": [], "span": {}, "seg": {}, "scope": [], "sym": []}
    for raw in open(path, encoding="latin-1"):
        kind, _, rest = raw.rstrip("\n").partition("\t")
        if kind not in recs:
            continue
        d = {}
        for m in re.finditer(r'(\w+)=("[^"]*"|[^,]*)', rest):
            d[m.group(1)] = m.group(2).strip('"')
        if kind in ("file", "span", "seg"):
            recs[kind][int(d["id"])] = d
        else:
            recs[kind].append(d)
    return recs

def main():
    ebsrc, dbg, rom_path, out = sys.argv[1:5]
    rom = open(rom_path, "rb").read()
    r = parse(dbg)
    srclines = {}
    def text(fid, n):
        if fid not in srclines:
            p = os.path.join(ebsrc, r["file"][fid]["name"])
            try:
                srclines[fid] = open(p, encoding="latin-1").read().split("\n")
            except OSError:
                srclines[fid] = []
        L = srclines[fid]
        return L[n - 1] if 0 < n <= len(L) else ""

    seg_rom = {}
    for sid, s in r["seg"].items():
        if "ooffs" in s:
            seg_rom[sid] = (int(s["start"], 16), int(s["ooffs"]))
    insns = {}
    for ln in r["line"]:
        if "span" not in ln or ln.get("type", "0") not in ("0", "2"):
            continue   # 0 = source line, 2 = macro expansion
        t = text(int(ln["file"]), int(ln["line"])).split(";")[0].strip()
        if ":" in t.split(" ")[0]:
            t = t.split(":", 1)[1].strip()
        word = t.split()[0].upper() if t else ""
        if word not in MNEMONICS:
            continue
        for sp in ln["span"].split("+"):
            s = r["span"][int(sp)]
            seg = int(s["seg"])
            if seg not in seg_rom:
                continue
            base, ooffs = seg_rom[seg]
            rom_off = ooffs + int(s["start"])
            insns[rom_off] = (word, int(s["size"]), base + int(s["start"]))

    widths = Counter()
    code_bytes = 0
    with open(out, "w") as f:
        for off in sorted(insns):
            word, size, addr = insns[off]
            code_bytes += size
            op = rom[off]
            f.write("%06X\t%06X\t%s\t%d\t%02X\n" % (off, addr, word, size, op))
            if word in ("LDA", "ADC", "AND", "CMP", "EOR", "ORA", "SBC", "BIT") and op in (
                    0xA9, 0x69, 0x29, 0xC9, 0x49, 0x09, 0xE9, 0x89):
                widths["A16" if size == 3 else "A8"] += 1
            if word in ("LDX", "LDY", "CPX", "CPY") and op in (0xA2, 0xA0, 0xE0, 0xC0):
                widths["X16" if size == 3 else "X8"] += 1
    procs = sum(1 for s in r["scope"] if s.get("type") != "scope" and "parent" in s)
    ops = Counter(v[0] for v in insns.values())
    indirect = sum(1 for o, v in insns.items() if v[0] in ("JMP", "JML", "JSR") and rom[o] in (0x6C, 0x7C, 0xDC, 0xFC))
    print("instructions: %d (%d bytes of code, %.1f%% of ROM)" % (len(insns), code_bytes, 100.0 * code_bytes / len(rom)))
    print("routines (scopes): %d" % procs)
    print("immediate widths seen: %s" % dict(widths))
    print("calls: JSL %d, JSR %d; indirect jumps/calls: %d" % (ops["JSL"], ops["JSR"], indirect))
    print("top mnemonics: %s" % ", ".join("%s %d" % kv for kv in ops.most_common(10)))

if __name__ == "__main__":
    main()
