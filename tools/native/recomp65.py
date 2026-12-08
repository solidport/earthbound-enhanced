#!/usr/bin/env python3
"""Static recompiler: EarthBound 65816 code -> C.

Inputs come from the user's own ROM and the ebsrc debug build (see
build_ebsrc.sh). The generated C is written to a local directory and is
never committed: it is derived from the game.

Usage: recomp65.py <rom.sfc> <codemap.tsv> <earthbound.dbg> <out-dir>

Model
- One C function per routine entry (vectors, call targets, ebsrc scopes).
- Branches inside a routine are gotos; calls are C calls that also push the
  real return address on the emulated stack (the game reads its stack).
- A return sets g_ret; callers check it against the expected return address
  and unwind if the game returned somewhere else (stack tricks are resolved
  by the dispatcher at the top level).
- Immediates use the width they were assembled with (known from ebsrc);
  memory operations follow the M/X flags at runtime.
"""
import os, sys
from collections import defaultdict
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ops65816 import OPS, MODE_LEN
import codemap as cm

CYCLES_PER_INSN = 3

def canon(a):
    bank, off = a >> 16, a & 0xFFFF
    if (bank & 0x7F) < 0x40 and off >= 0x8000:
        return 0xC00000 | ((bank & 0x3F) << 16) | off
    if bank >= 0x40 and bank < 0x7E:
        return 0xC00000 | ((bank & 0x3F) << 16) | off
    if bank >= 0x80 and bank < 0xC0:
        return canon(a & 0x7FFFFF)
    return a

def rom_off(a):
    return canon(a) & 0x3FFFFF

class Program:
    def __init__(self, rom, codemap_path, dbg_path):
        self.rom = rom
        self.insn = {}                       # canonical addr -> (len, mnem, mode)
        for line in open(codemap_path):
            off, snes, mn, size, op = line.rstrip("\n").split("\t")
            a = canon(int(snes, 16))
            opc = int(op, 16)
            mnem, mode = OPS[opc]
            self.insn[a] = (int(size), mnem, mode)
        self._fix_split_immediates()
        self.entries = set()
        self._vectors()
        self._scopes(dbg_path)
        self._call_targets()
        self._enhancement_hooks()

    def _fix_split_immediates(self):
        """ebsrc occasionally writes a 16-bit immediate as an 8-bit one plus a
        lone $00 byte (to work around the assembler's width tracking). At
        runtime the CPU executes one 16-bit instruction, so merge them."""
        for a in sorted(self.insn):
            if a not in self.insn:
                continue
            size, mn, mode = self.insn[a]
            if mode in ("immM", "immX") and size == 2:
                nxt = canon(a + 2)
                n = self.insn.get(nxt)
                if n and n[0] == 1 and n[1] in ("BRK", "COP", "WDM"):
                    self.insn[a] = (3, mn, mode)
                    del self.insn[nxt]

    def u8(self, a):
        return self.rom[rom_off(a)]

    def operand(self, a, n):
        v = 0
        for i in range(n):
            v |= self.rom[rom_off(a + 1 + i)] << (8 * i)
        return v

    def _vectors(self):
        self.vectors = {}
        for name, at in [("nmi", 0xFFEA), ("irq", 0xFFEE), ("reset", 0xFFFC), ("emu_nmi", 0xFFFA), ("emu_irq", 0xFFFE)]:
            v = self.rom[at] | self.rom[at + 1] << 8
            a = canon(v)
            self.vectors[name] = a
            if a in self.insn:
                self.entries.add(a)

    def _enhancement_hooks(self):
        """Calls into the port's runtime at a few chosen instructions, for
        enhancements that need the game's cooperation. Each hook does nothing
        unless its feature is switched on, so the original game is unchanged.

        oam_xhigh: RENDER_SPRITE_TO_OAM drops sprite tiles whose X is outside
        -256..255 (the high byte of X must be $00 or $FF). In widescreen the
        hook lets X 256..255+margin through as a 9-bit X, so people and
        enemies are drawn in the right-hand side area too."""
        self.hooks = {}
        start = self.syms.get("RENDER_SPRITE_TO_OAM")
        if start is None:
            print("warning: RENDER_SPRITE_TO_OAM not found, widescreen sprite hook skipped")
            return
        a, seq = start, []
        for _ in range(80):
            info = self.insn.get(a)
            if not info:
                break
            seq.append((a, info))
            a = canon(a + info[0])
        for i in range(len(seq) - 2):
            (a0, i0), (a1, i1), (a2, i2) = seq[i], seq[i + 1], seq[i + 2]
            if i0[1] == "XBA" and i1[1] == "BEQ" and i2[1] == "CMP" and i2[2] == "immM":
                self.hooks[a1] = "eb_hook_oam_xhigh();"   # at the BEQ: every sprite tile
                print("hook oam_xhigh at %06X" % a1)
                return
        print("warning: widescreen sprite hook pattern not found")

    def _scopes(self, dbg_path):
        """Every global code label in ebsrc starts a routine (one routine per
        file); local @labels are branch targets inside routines."""
        r = cm.parse(dbg_path)
        self.syms = {}
        for s in r["sym"]:
            if "val" in s and s.get("name") and not s["name"].startswith("@"):
                try:
                    self.syms.setdefault(s["name"], canon(int(s["val"], 16)))
                except ValueError:
                    pass
        for s in r["sym"]:
            if s.get("type") != "lab" or s.get("name", "").startswith("@") or "val" not in s:
                continue
            a = canon(int(s["val"], 16))
            if a in self.insn:
                self.entries.add(a)

    def _call_targets(self):
        for a, (size, mn, mode) in self.insn.items():
            if mn == "PEA":                       # pushed return address - 1
                t = canon((a & 0xFF0000) | ((self.operand(a, 2) + 1) & 0xFFFF))
                if t in self.insn:
                    self.entries.add(t)
            if mn == "PER":
                o = self.operand(a, 2)
                rel = o - 0x10000 if o >= 0x8000 else o
                t = canon((a & 0xFF0000) | ((a + 3 + rel + 1) & 0xFFFF))
                if t in self.insn:
                    self.entries.add(t)
            if mn == "JSR" and mode == "abs":
                t = canon((a & 0xFF0000) | self.operand(a, 2))
            elif mn == "JSL":
                t = canon(self.operand(a, 3))
            else:
                continue
            if t in self.insn:
                self.entries.add(t)

def fname(a):
    return "f_%06X" % a

def ea_expr(mode, o):
    if mode == "dp":    return "(uint16_t)(cpu.D + 0x%02X)" % o
    if mode == "dpx":   return "(uint16_t)(cpu.D + 0x%02X + cpu.X)" % o
    if mode == "dpy":   return "(uint16_t)(cpu.D + 0x%02X + cpu.Y)" % o
    if mode == "idp":   return "((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X)))" % o
    if mode == "idpx":  return "((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X + cpu.X)))" % o
    if mode == "idpy":  return "(((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.D + 0x%02X))) + cpu.Y)" % o
    if mode == "ildp":  return "rd24b0((uint16_t)(cpu.D + 0x%02X))" % o
    if mode == "ildpy": return "(rd24b0((uint16_t)(cpu.D + 0x%02X)) + cpu.Y)" % o
    if mode == "sr":    return "(uint16_t)(cpu.S + 0x%02X)" % o
    if mode == "isry":  return "(((uint32_t)cpu.DB << 16 | rd16b0((uint16_t)(cpu.S + 0x%02X))) + cpu.Y)" % o
    if mode == "abs":   return "((uint32_t)cpu.DB << 16 | 0x%04X)" % o
    if mode == "absx":  return "(((uint32_t)cpu.DB << 16 | 0x%04X) + cpu.X)" % o
    if mode == "absy":  return "(((uint32_t)cpu.DB << 16 | 0x%04X) + cpu.Y)" % o
    if mode == "long":  return "0x%06Xu" % o
    if mode == "longx": return "(0x%06Xu + cpu.X)" % o
    raise ValueError(mode)

BRANCH_COND = {"BPL": "!(cpu.P & FN)", "BMI": "(cpu.P & FN)", "BVC": "!(cpu.P & FV)",
               "BVS": "(cpu.P & FV)", "BCC": "!(cpu.P & FC)", "BCS": "(cpu.P & FC)",
               "BNE": "!(cpu.P & FZ)", "BEQ": "(cpu.P & FZ)", "BRA": "1"}
FLAG_OPS = {"CLC": "cpu.P &= ~FC;", "SEC": "cpu.P |= FC;", "CLI": "cpu.P &= ~FI;", "SEI": "cpu.P |= FI;",
            "CLV": "cpu.P &= ~FV;", "CLD": "cpu.P &= ~FD;", "SED": "cpu.P |= FD;"}
SIMPLE = {"TAX": "op_tax();", "TAY": "op_tay();", "TXA": "op_txa();", "TYA": "op_tya();", "TXS": "op_txs();",
          "TSX": "op_tsx();", "TXY": "op_txy();", "TYX": "op_tyx();", "TCD": "op_tcd();", "TDC": "op_tdc();",
          "TCS": "op_tcs();", "TSC": "op_tsc();", "INX": "op_inx();", "INY": "op_iny();", "DEX": "op_dex();",
          "DEY": "op_dey();", "XBA": "op_xba();", "XCE": "op_xce();", "NOP": "", "PHA": "op_pha();",
          "PLA": "op_pla();", "PHX": "op_phx();", "PLX": "op_plx();", "PHY": "op_phy();", "PLY": "op_ply();",
          "PHP": "push8(cpu.P);", "PLP": "op_plp();", "PHB": "push8(cpu.DB);", "PLB": "op_plb();",
          "PHD": "push16(cpu.D);", "PLD": "op_pld();", "PHK": "push8(cpu.PB);",
          "WAI": "rt_wait_interrupt();"}
MEM_OPS = {"LDA": "op_lda", "LDX": "op_ldx", "LDY": "op_ldy", "STA": "op_sta", "STX": "op_stx",
           "STY": "op_sty", "STZ": "op_stz", "ORA": "op_ora", "AND": "op_and", "EOR": "op_eor",
           "ADC": "op_adc", "SBC": "op_sbc", "CMP": "op_cmp", "CPX": "op_cpx", "CPY": "op_cpy",
           "BIT": "op_bit", "INC": "op_inc", "DEC": "op_dec", "ASL": "op_asl", "LSR": "op_lsr",
           "ROL": "op_rol", "ROR": "op_ror", "TSB": "op_tsb", "TRB": "op_trb"}

def imm_code(mn, v, wide):
    w = "16" if wide else "8"
    if mn in ("ORA", "AND", "EOR", "ADC", "SBC"):
        return "alu_%s%s(0x%X);" % (mn.lower(), w, v)
    if mn in ("LDA", "LDX", "LDY"):
        return "imm_%s%s(0x%X);" % (mn.lower(), w, v)
    if mn == "CMP": return "cmp%s((uint%s_t)cpu.A, 0x%X);" % (w, w, v)
    if mn == "CPX": return "cmp%s((uint%s_t)cpu.X, 0x%X);" % (w, w, v)
    if mn == "CPY": return "cmp%s((uint%s_t)cpu.Y, 0x%X);" % (w, w, v)
    if mn == "BIT": return "bit%s(0x%X, 1);" % (w, v)
    raise ValueError(mn)

def call_check(expected):
    return "SHADOW_POP(); if (g_ret != 0x%06Xu) return;" % expected

def shadow_push(expected):
    return "SHADOW_PUSH(0x%06Xu);" % expected

class FuncGen:
    def __init__(self, prog, entry):
        self.p, self.entry = prog, entry
        self.body = {}          # addr -> list of C lines (without labels)
        self.labels = set()
        self.unknown = 0

    def target_call(self, t):
        """C statement that runs code at t as a call (returns when it returns)."""
        if t in self.p.entries:
            return "%s();" % fname(t)
        return "rt_dispatch(0x%06Xu);" % t

    def build(self):
        work = [self.entry]
        seen = set()
        while work:
            a = work.pop()
            while a not in seen:
                seen.add(a)
                info = self.p.insn.get(a)
                if not info:
                    self.body[a] = ["rt_unknown(0x%06Xu, 0x%06Xu); return;" % (a, self.entry)]
                    self.unknown += 1
                    break
                size, mn, mode = info
                code, nexts, falls = self.emit(a, size, mn, mode)
                if a in self.p.hooks:
                    code = [self.p.hooks[a]] + code
                self.body[a] = code
                for t in nexts:
                    self.labels.add(t)
                    if t not in seen:
                        work.append(t)
                if not falls:
                    break
                a = canon(a + size)
                if a in seen:
                    self.labels.add(a)
        return self

    def emit(self, a, size, mn, mode):
        p = self.p
        nxt = canon(a + size)
        tick = "TICK(%d);" % CYCLES_PER_INSN
        o = p.operand(a, size - 1) if size > 1 else 0
        bank = a & 0xFF0000
        if mn in BRANCH_COND:
            rel = o - 0x100 if o >= 0x80 else o
            t = canon((a & 0xFF0000) | ((a + 2 + rel) & 0xFFFF))
            if mn == "BRA":
                return ["%s goto L_%06X;" % (tick, t)], [t], False
            return ["%s if (%s) goto L_%06X;" % (tick, BRANCH_COND[mn], t)], [t], True
        if mn == "BRL":
            rel = o - 0x10000 if o >= 0x8000 else o
            t = canon((a & 0xFF0000) | ((a + 3 + rel) & 0xFFFF))
            return ["%s goto L_%06X;" % (tick, t)], [t], False
        if mn in ("JMP", "JML") and mode in ("abs", "long"):
            t = canon(bank | o) if mode == "abs" else canon(o)
            setpb = "" if mode == "abs" else "cpu.PB = 0x%02X; " % (o >> 16)
            if t in p.entries and t != self.entry:
                return ["%s %s%s return;" % (tick, setpb, self.target_call(t))], [], False
            return ["%s %sgoto L_%06X;" % (tick, setpb, t)], [t], False
        if mn == "JMP" and mode == "ind":
            return ["%s rt_dispatch((uint32_t)cpu.PB << 16 | rd16(0x%04X)); return;" % (tick, o)], [], False
        if mn == "JMP" and mode == "indx":
            return ["%s rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(0x%04X + cpu.X))); return;" % (tick, o)], [], False
        if mn == "JML" and mode == "indl":
            return ["%s { uint32_t t = rd16(0x%04X) | (uint32_t)rd8(0x%04X) << 16; cpu.PB = (uint8_t)(t >> 16); rt_dispatch(t); } return;" % (tick, o, (o + 2) & 0xFFFF)], [], False
        if mn == "JSR":
            ret = (a + 2) & 0xFFFF
            if mode == "abs":
                call = self.target_call(canon(bank | o))
            else:
                call = "rt_dispatch((uint32_t)cpu.PB << 16 | rd16((uint32_t)cpu.PB << 16 | (uint16_t)(0x%04X + cpu.X)));" % o
            return ["%s push16(0x%04X); %s %s %s" % (tick, ret, shadow_push(nxt), call, call_check(nxt))], [], True
        if mn == "JSL":
            ret = (a + 3) & 0xFFFF
            return ["%s push8(cpu.PB); push16(0x%04X); cpu.PB = 0x%02X; %s %s %s"
                    % (tick, ret, o >> 16, shadow_push(nxt), self.target_call(canon(o)), call_check(nxt))], [], True
        if mn == "RTS":
            return ["%s { uint16_t r = pull16(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); } return;" % tick], [], False
        if mn == "RTL":
            return ["%s { uint16_t r = pull16(); cpu.PB = pull8(); rt_return(rt_canon((uint32_t)cpu.PB << 16 | (uint16_t)(r + 1))); } return;" % tick], [], False
        if mn == "RTI":
            return ["%s { cpu.P = pull8(); fix_p(); uint16_t r = pull16(); if (!cpu.E) cpu.PB = pull8(); g_ret = rt_canon((uint32_t)cpu.PB << 16 | r); } return;" % tick], [], False
        if mn in ("STP", "BRK", "COP"):
            return ["rt_stop(0x%06Xu); return;" % a], [], False
        if mn == "WDM":
            return [""], [], True
        if mn in FLAG_OPS:
            return [FLAG_OPS[mn]], [], True
        if mn in SIMPLE:
            return [SIMPLE[mn]], [], True
        if mn == "REP": return ["op_rep(0x%02X);" % o], [], True
        if mn == "SEP": return ["op_sep(0x%02X);" % o], [], True
        if mn in ("MVN", "MVP"):
            return ["op_%s(0x%02X, 0x%02X);" % (mn.lower(), o & 0xFF, o >> 8)], [], True
        if mn == "PEA": return ["push16(0x%04X);" % o], [], True
        if mn == "PEI": return ["push16(rd16b0((uint16_t)(cpu.D + 0x%02X)));" % o], [], True
        if mn == "PER":
            rel = o - 0x10000 if o >= 0x8000 else o
            return ["push16(0x%04X);" % ((a + 3 + rel) & 0xFFFF)], [], True
        if mode == "acc":
            return ["acc_%s();" % mn.lower()], [], True
        if mode in ("immM", "immX"):
            return [imm_code(mn, o, size == 3)], [], True
        if mn in MEM_OPS:
            return ["%s(%s);" % (MEM_OPS[mn], ea_expr(mode, o))], [], True
        raise ValueError("unhandled %s %s at %06X" % (mn, mode, a))


def render_function(fg):
    """Render with labels on every instruction that is a jump target."""
    p = fg.p
    addrs = sorted(k for k in fg.body if isinstance(k, int))
    fall_gotos = {}
    for i, a in enumerate(addrs):
        code = fg.body[a]
        last = code[-1] if code else ""
        size = p.insn[a][0] if a in p.insn else 0
        ends = last.endswith("return;") or (" goto L_" in last and " if (" not in last)
        if size and not ends:
            nxt = canon(a + size)
            if i + 1 >= len(addrs) or addrs[i + 1] != nxt:
                fall_gotos[a] = nxt
                fg.labels.add(nxt)
    lines = ["void %s(void)" % fname(fg.entry), "{", "    RT_ENTER(0x%06Xu);" % fg.entry, "    goto L_%06X;" % fg.entry]
    fg.labels.add(fg.entry)
    for a in addrs:
        lbl = "L_%06X: " % a if a in fg.labels else ""
        stmt = " ".join(x for x in fg.body[a] if x) or ";"
        lines.append("    %s%s" % (lbl, stmt))
        if a in fall_gotos:
            lines.append("    goto L_%06X;" % fall_gotos[a])
    lines.append("}")
    return "\n".join(lines)

def main():
    rom_path, codemap_path, dbg_path, out_dir = sys.argv[1:5]
    rom = open(rom_path, "rb").read()
    if len(rom) % 1024 == 512:
        rom = rom[512:]
    prog = Program(rom, codemap_path, dbg_path)
    os.makedirs(out_dir, exist_ok=True)

    by_bank = defaultdict(list)
    unknown = 0
    for e in sorted(prog.entries):
        fg = FuncGen(prog, e).build()
        unknown += fg.unknown
        by_bank[e >> 16].append(render_function(fg))

    hdr = ['#include "cpu65.h"', "uint32_t rt_canon(uint32_t a);"]
    hdr += ["void %s(void);" % fname(e) for e in sorted(prog.entries)]
    open(os.path.join(out_dir, "game.h"), "w").write("\n".join(hdr) + "\n")
    for bank, funcs in by_bank.items():
        with open(os.path.join(out_dir, "bank_%02X.c" % bank), "w") as f:
            f.write('#include "game.h"\n\n')
            f.write("\n\n".join(funcs) + "\n")
    with open(os.path.join(out_dir, "dispatch.c"), "w") as f:
        f.write('#include "game.h"\n#include "eb_game.h"\n#include <stddef.h>\n\n')
        f.write("void spc_exec(void);\n")
        f.write("const eb_func_entry_t g_functions[] = {\n")
        for e in sorted(prog.entries):
            f.write("    { 0x%06Xu, %s },\n" % (e, fname(e)))
        f.write("};\n")
        f.write("const eb_game_t eb_game = {\n")
        f.write("    EB_GAME_MAGIC, EB_ABI_HASH, g_functions, %d,\n" % len(prog.entries))
        f.write("    0x%06Xu, 0x%06Xu, 0x%06Xu,\n" % (prog.vectors["nmi"], prog.vectors["irq"], prog.vectors["reset"]))
        f.write("    spc_exec, __DATE__ \" \" __TIME__\n};\n")
    total = sum(len(v) for v in by_bank.values())
    print("generated %d functions in %d files; %d unresolved instruction references"
          % (total, len(by_bank), unknown))
    print("vectors: " + ", ".join("%s=%06X" % kv for kv in prog.vectors.items()))

if __name__ == "__main__":
    main()
