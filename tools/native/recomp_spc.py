#!/usr/bin/env python3
"""Static recompiler for EarthBound's SPC700 sound driver -> C.

The driver is read from the user's ROM (audio pack 1, uploaded to the sound
processor at boot). Code is found by following control flow from the entry
point; every instruction becomes C, and a switch on the program counter lets
the driver pause and resume (and follow its computed jumps) without any
runtime instruction decoding. Output is written locally, never committed.

Usage: recomp_spc.py <rom.sfc> <out-dir>
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from spc700ops import OPS

PACK1 = 0x260000
ENTRY = 0x0500

def load_pack(rom, off, image):
    loaded = []
    while True:
        n = rom[off] | rom[off + 1] << 8
        if n == 0:
            break
        dest = rom[off + 2] | rom[off + 3] << 8
        image[dest:dest + n] = rom[off + 4:off + 4 + n]
        loaded.append((dest, n))
        off += 4 + n
    return loaded

def s8(v):
    return v - 0x100 if v >= 0x80 else v

ALU = {"OR": "s_or", "AND": "s_and", "EOR": "s_eor", "ADC": "s_adc", "SBC": "s_sbc"}
COND = {"BPL": "!(spc.psw & SN)", "BMI": "(spc.psw & SN)", "BVC": "!(spc.psw & SV)",
        "BVS": "(spc.psw & SV)", "BCC": "!(spc.psw & SC)", "BCS": "(spc.psw & SC)",
        "BNE": "!(spc.psw & SZ)", "BEQ": "(spc.psw & SZ)"}

class Gen:
    def __init__(self, image, code_lo, code_hi):
        self.img = image
        self.lo, self.hi = code_lo, code_hi      # the driver's code block
        self.insn = {}            # addr -> (mn, mode, length, cycles)
        self.extra_targets = set()

    def b(self, a):
        return self.img[a & 0xFFFF]

    def discover(self, entries):
        work = list(entries)
        while work:
            a = work.pop()
            while a not in self.insn and self.lo <= a < self.hi:
                opc = self.b(a)
                mn, mode, ln, cy = OPS[opc]
                self.insn[a] = (mn, mode, ln, cy)
                o1, o2 = self.b(a + 1), self.b(a + 2)
                absv = o1 | o2 << 8
                nxt = (a + ln) & 0xFFFF
                if mn in COND or mn == "BRA":
                    work.append((a + 2 + s8(o1)) & 0xFFFF)
                elif mn in ("BBS", "BBC", "CBNE") or (mn == "DBNZ" and mode == "dp_rel"):
                    work.append((a + 3 + s8(o2)) & 0xFFFF)
                elif mn == "DBNZ":
                    work.append((a + 2 + s8(o1)) & 0xFFFF)
                elif mn in ("JMP", "CALL") and mode == "abs":
                    work.append(absv)
                elif mn == "JMP" and mode == "iabsx":
                    # static jump table: follow entries that point into code space
                    for k in range(128):
                        t = self.b(absv + 2 * k) | self.b(absv + 2 * k + 1) << 8
                        if not (self.lo <= t < self.hi):
                            break
                        work.append(t)
                        self.extra_targets.add(t)
                if mn in ("JMP", "RET", "RETI", "BRA", "STOP", "SLEEP", "BRK") or (mn == "JMP"):
                    break
                if mn in ("TCALL", "PCALL"):
                    pass
                a = nxt

    def scan_tables(self):
        """Find address tables in the driver's data areas (runs of 3+ words
        that all point into its code) and use every entry as an entry point.
        The driver dispatches through such tables with calculated jumps."""
        covered = set()
        for a, (mn, mode, ln, cy) in self.insn.items():
            covered.update(range(a, a + ln))
        found = set()
        a = self.lo
        while a + 6 <= self.hi:
            run = []
            p = a
            while p + 2 <= self.hi and p not in covered and (p + 1) not in covered:
                t = self.img[p] | self.img[p + 1] << 8
                if not (self.lo <= t < self.hi):
                    break
                run.append(t)
                p += 2
            if len(run) >= 3:
                found.update(run)
                a = p
            else:
                a += 1
        new = [t for t in found if t not in self.insn]
        self.extra_targets.update(found)
        return new

    def lbl(self, a):
        return "S_%04X" % a

    def goto(self, t):
        if t in self.insn:
            return "SPC_GOTO(0x%04X, %s);" % (t, self.lbl(t))
        return "spc.pc = 0x%04X; goto dispatch;" % t

    def emit(self, a):
        mn, mode, ln, cy = self.insn[a]
        o1, o2 = self.b(a + 1), self.b(a + 2)
        absv = o1 | o2 << 8
        nxt = (a + ln) & 0xFFFF
        tick = "SPC_TICK(%d);" % cy
        addr = {
            "A_dp": "SDP(0x%02X)" % o1, "A_abs": "0x%04X" % absv, "A_ix": "SDP(spc.x)",
            "A_idpx": "sdp16((uint8_t)(0x%02X + spc.x))" % o1, "A_dpx": "SDP((uint8_t)(0x%02X + spc.x))" % o1,
            "A_absx": "(uint16_t)(0x%04X + spc.x)" % absv, "A_absy": "(uint16_t)(0x%04X + spc.y)" % absv,
            "A_idpy": "(uint16_t)(sdp16(0x%02X) + spc.y)" % o1,
        }
        # ---- ALU on A
        if mn in ALU or mn == "CMP":
            if mode == "A_imm":
                v = "0x%02X" % o1
            elif mode in addr:
                v = "srd(%s)" % addr[mode]
            else:
                v = None
            if v is not None:
                if mn == "CMP":
                    return tick + " s_cmp(spc.a, %s);" % v
                return tick + " spc.a = %s(spc.a, %s);" % (ALU[mn], v)
            if mode in ("dp_dp", "dp_imm", "ix_iy"):
                if mode == "dp_dp": src, dst = "srd(SDP(0x%02X))" % o1, "SDP(0x%02X)" % o2
                elif mode == "dp_imm": src, dst = "0x%02X" % o1, "SDP(0x%02X)" % o2
                else: src, dst = "srd(SDP(spc.y))", "SDP(spc.x)"
                if mn == "CMP":
                    return tick + " { uint8_t s_ = %s; s_cmp(srd(%s), s_); }" % (src, dst)
                return tick + " { uint8_t s_ = %s; uint16_t d_ = %s; swr(d_, %s(srd(d_), s_)); }" % (src, dst, ALU[mn])
            # CMP X/Y forms
            reg = {"X": "spc.x", "Y": "spc.y"}[mode[0]]
            kind = mode[2:]
            v = {"imm": "0x%02X" % o1, "dp": "srd(SDP(0x%02X))" % o1, "abs": "srd(0x%04X)" % absv}[kind]
            return tick + " s_cmp(%s, %s);" % (reg, v)
        # ---- moves
        if mn == "MOV":
            loads = {
                "A_imm": ("a", "0x%02X" % o1), "X_imm": ("x", "0x%02X" % o1), "Y_imm": ("y", "0x%02X" % o1),
                "X_dp": ("x", "srd(SDP(0x%02X))" % o1), "X_dpy": ("x", "srd(SDP((uint8_t)(0x%02X + spc.y)))" % o1),
                "X_abs": ("x", "srd(0x%04X)" % absv), "Y_dp": ("y", "srd(SDP(0x%02X))" % o1),
                "Y_dpx": ("y", "srd(SDP((uint8_t)(0x%02X + spc.x)))" % o1), "Y_abs": ("y", "srd(0x%04X)" % absv),
                "X_A": ("x", "spc.a"), "A_X": ("a", "spc.x"), "A_Y": ("a", "spc.y"), "Y_A": ("y", "spc.a"),
                "X_SP": ("x", "spc.sp"),
            }
            if mode in addr:
                return tick + " spc.a = snz(srd(%s));" % addr[mode]
            if mode in loads:
                r, v = loads[mode]
                return tick + " spc.%s = snz(%s);" % (r, v)
            stores = {
                "dp_A": ("SDP(0x%02X)" % o1, "spc.a"), "abs_A": ("0x%04X" % absv, "spc.a"),
                "ix_A": ("SDP(spc.x)", "spc.a"), "idpx_A": ("sdp16((uint8_t)(0x%02X + spc.x))" % o1, "spc.a"),
                "dpx_A": ("SDP((uint8_t)(0x%02X + spc.x))" % o1, "spc.a"),
                "absx_A": ("(uint16_t)(0x%04X + spc.x)" % absv, "spc.a"),
                "absy_A": ("(uint16_t)(0x%04X + spc.y)" % absv, "spc.a"),
                "idpy_A": ("(uint16_t)(sdp16(0x%02X) + spc.y)" % o1, "spc.a"),
                "dp_X": ("SDP(0x%02X)" % o1, "spc.x"), "dpy_X": ("SDP((uint8_t)(0x%02X + spc.y))" % o1, "spc.x"),
                "abs_X": ("0x%04X" % absv, "spc.x"), "dp_Y": ("SDP(0x%02X)" % o1, "spc.y"),
                "dpx_Y": ("SDP((uint8_t)(0x%02X + spc.x))" % o1, "spc.y"), "abs_Y": ("0x%04X" % absv, "spc.y"),
                "dp_imm": ("SDP(0x%02X)" % o2, "0x%02X" % o1),
                "dp_dp": ("SDP(0x%02X)" % o2, "srd(SDP(0x%02X))" % o1),
            }
            if mode in stores:
                d, v = stores[mode]
                return tick + " swr(%s, %s);" % (d, v)
            if mode == "SP_X": return tick + " spc.sp = spc.x;"
            if mode == "A_ixinc": return tick + " spc.a = snz(srd(SDP(spc.x))); spc.x++;"
            if mode == "ixinc_A": return tick + " swr(SDP(spc.x), spc.a); spc.x++;"
        # ---- read-modify-write
        if mn in ("ASL", "ROL", "LSR", "ROR", "INC", "DEC"):
            f = "s_" + mn.lower()
            if mode in ("A", "X", "Y"):
                return tick + " spc.%s = %s(spc.%s);" % (mode.lower(), f, mode.lower())
            d = {"dp": "SDP(0x%02X)" % o1, "abs": "0x%04X" % absv, "dpx": "SDP((uint8_t)(0x%02X + spc.x))" % o1}[mode]
            return tick + " { uint16_t d_ = %s; swr(d_, %s(srd(d_))); }" % (d, f)
        if mn in ("INCW", "DECW"):
            op = "+" if mn == "INCW" else "-"
            return tick + " { uint16_t v_ = (uint16_t)(sdp16(0x%02X) %s 1); swdp16(0x%02X, v_); sflag(SN, v_ & 0x8000); sflag(SZ, v_ == 0); }" % (o1, op, o1)
        if mn == "ADDW": return tick + " s_addw(sdp16(0x%02X));" % o1
        if mn == "SUBW": return tick + " s_subw(sdp16(0x%02X));" % o1
        if mn == "CMPW": return tick + " s_cmpw(sdp16(0x%02X));" % o1
        if mn == "MOVW":
            if mode == "YA_dp": return tick + " s_setya(sdp16(0x%02X));" % o1
            return tick + " swdp16(0x%02X, SYA);" % o1
        if mn in ("SET1", "CLR1"):
            bit = int(mode[5])
            if mn == "SET1":
                return tick + " { uint16_t d_ = SDP(0x%02X); swr(d_, (uint8_t)(srd(d_) | 0x%02X)); }" % (o1, 1 << bit)
            return tick + " { uint16_t d_ = SDP(0x%02X); swr(d_, (uint8_t)(srd(d_) & 0x%02X)); }" % (o1, 0xFF ^ (1 << bit))
        if mn in ("TSET1", "TCLR1"):
            body = "(uint8_t)(v_ | spc.a)" if mn == "TSET1" else "(uint8_t)(v_ & ~spc.a)"
            return tick + " { uint8_t v_ = srd(0x%04X); snz((uint8_t)(spc.a - v_)); swr(0x%04X, %s); }" % (absv, absv, body)
        if mn in ("OR1", "OR1N", "AND1", "AND1N", "EOR1", "MOV1", "NOT1"):
            m = "0x%04X" % absv
            if mn == "OR1": return tick + " if (s_mbit(%s)) spc.psw |= SC;" % m
            if mn == "OR1N": return tick + " if (!s_mbit(%s)) spc.psw |= SC;" % m
            if mn == "AND1": return tick + " if (!s_mbit(%s)) spc.psw &= ~SC;" % m
            if mn == "AND1N": return tick + " if (s_mbit(%s)) spc.psw &= ~SC;" % m
            if mn == "EOR1": return tick + " if (s_mbit(%s)) spc.psw ^= SC;" % m
            if mn == "NOT1": return tick + " s_set_mbit(%s, !s_mbit(%s));" % (m, m)
            if mode == "C_mbit": return tick + " sflag(SC, s_mbit(%s));" % m
            return tick + " s_set_mbit(%s, spc.psw & SC);" % m
        # ---- stack / flags / misc
        if mn == "PUSH": return tick + " spush(spc.%s);" % ("psw" if mode == "PSW" else mode.lower())
        if mn == "POP":
            return tick + " spc.%s = spop();" % ("psw" if mode == "PSW" else mode.lower())
        simple = {"NOP": "", "CLRP": "spc.psw &= ~SP_;", "SETP": "spc.psw |= SP_;", "CLRC": "spc.psw &= ~SC;",
                  "SETC": "spc.psw |= SC;", "EI": "spc.psw |= SI;", "DI": "spc.psw &= ~SI;",
                  "CLRV": "spc.psw &= ~(SV | SH);", "NOTC": "spc.psw ^= SC;", "MUL": "s_mul();",
                  "DIV": "s_div();", "DAA": "s_daa();", "DAS": "s_das();",
                  "XCN": "spc.a = snz((uint8_t)(spc.a >> 4 | spc.a << 4));"}
        if mn in simple: return tick + " " + simple[mn]
        # ---- control flow
        if mn in COND:
            t = (a + 2 + s8(o1)) & 0xFFFF
            return tick + " if (%s) { SPC_TICK(2); %s }" % (COND[mn], self.goto(t))
        if mn == "BRA":
            return tick + " " + self.goto((a + 2 + s8(o1)) & 0xFFFF)
        if mn in ("BBS", "BBC"):
            bit = int(mode[5])
            t = (a + 3 + s8(o2)) & 0xFFFF
            test = "(srd(SDP(0x%02X)) & 0x%02X)" % (o1, 1 << bit)
            if mn == "BBC": test = "!" + test
            return tick + " if (%s) { SPC_TICK(2); %s }" % (test, self.goto(t))
        if mn == "CBNE":
            t = (a + 3 + s8(o2)) & 0xFFFF
            d = "SDP(0x%02X)" % o1 if mode == "dp_rel" else "SDP((uint8_t)(0x%02X + spc.x))" % o1
            return tick + " if (spc.a != srd(%s)) { SPC_TICK(2); %s }" % (d, self.goto(t))
        if mn == "DBNZ":
            if mode == "Y_rel":
                t = (a + 2 + s8(o1)) & 0xFFFF
                return tick + " if (--spc.y) { SPC_TICK(2); %s }" % self.goto(t)
            t = (a + 3 + s8(o2)) & 0xFFFF
            return tick + " { uint16_t d_ = SDP(0x%02X); uint8_t v_ = (uint8_t)(srd(d_) - 1); swr(d_, v_); if (v_) { SPC_TICK(2); %s } }" % (o1, self.goto(t))
        if mn == "JMP" and mode == "abs":
            return tick + " " + self.goto(absv)
        if mn == "JMP":
            return tick + " spc.pc = srd16((uint16_t)(0x%04X + spc.x)); goto dispatch;" % absv
        if mn == "CALL":
            return tick + " spush16(0x%04X); %s" % (nxt, self.goto(absv))
        if mn == "TCALL":
            n = int(mode[5:])
            return tick + " spush16(0x%04X); spc.pc = srd16(0x%04X); goto dispatch;" % (nxt, 0xFFDE - 2 * n)
        if mn == "PCALL":
            return tick + " spush16(0x%04X); spc.pc = 0xFF%02X; goto dispatch;" % (nxt, o1)
        if mn == "RET":
            return tick + " spc.pc = spop16(); goto dispatch;"
        if mn == "RETI":
            return tick + " spc.psw = spop(); spc.pc = spop16(); goto dispatch;"
        if mn == "BRK":
            return tick + " spush16(0x%04X); spush(spc.psw); spc.psw |= SB; spc.psw &= ~SI; spc.pc = srd16(0xFFDE); goto dispatch;" % nxt
        if mn in ("SLEEP", "STOP"):
            return tick + " spc.halted = 1; spc.pc = 0x%04X; return;" % a
        raise ValueError("unhandled %s %s at %04X" % (mn, mode, a))

    def render(self):
        addrs = sorted(self.insn)
        out = ['#include "spc_cpu.h"', "", "void spc_exec(void)", "{", "    goto dispatch;"]
        for i, a in enumerate(addrs):
            out.append("%s: %s" % (self.lbl(a), self.emit(a)))
            mn, mode, ln, cy = self.insn[a]
            nxt = (a + ln) & 0xFFFF
            ends = mn in ("JMP", "RET", "RETI", "BRA", "STOP", "SLEEP", "BRK", "TCALL", "PCALL")
            if not ends and (i + 1 >= len(addrs) or addrs[i + 1] != nxt):
                out.append("    %s" % self.goto(nxt))
        out.append("dispatch:")
        out.append("    if (spc.cyc >= spc.target || spc.halted) return;")
        out.append("    switch (spc.pc) {")
        for a in addrs:
            out.append("    case 0x%04X: goto %s;" % (a, self.lbl(a)))
        out.append("    case 0xFFC0: spc_enter_ipl(); return;   /* back to the boot loader */")
        out.append("    default: spc_unknown(spc.pc); return;")
        out.append("    }")
        out.append("}")
        return "\n".join(out) + "\n"

def main():
    rom_path, out_dir = sys.argv[1:3]
    rom = open(rom_path, "rb").read()
    if len(rom) % 1024 == 512:
        rom = rom[512:]
    image = bytearray(0x10000)
    loaded = load_pack(rom, PACK1, image)
    code = [b for b in loaded if b[0] == ENTRY][0]
    g = Gen(image, code[0], code[0] + code[1])
    g.discover([ENTRY])
    for _ in range(4):                      # tables can lead to more code and tables
        new = g.scan_tables()
        if not new:
            break
        g.discover(new)
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "spc_driver.c"), "w") as f:
        f.write(g.render())
    lo, hi = min(g.insn), max(g.insn)
    print("sound driver: %d instructions translated (%04X-%04X), %d table targets; pack 1 blocks: %s"
          % (len(g.insn), lo, hi, len(g.extra_targets), ", ".join("%04X+%d" % b for b in loaded)))

if __name__ == "__main__":
    main()
