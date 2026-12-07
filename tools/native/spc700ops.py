"""SPC700 opcode table: opcode -> (mnemonic, mode, length, cycles).

Modes name the operand layout; the recompiler turns each into C.
Cycles are base cycles (taken branches add 2 in the generated code).
"""

OPS = {}

def op(code, mn, mode, length, cycles):
    OPS[code] = (mn, mode, length, cycles)

# ALU families: OR AND EOR CMP ADC SBC share layouts
for base, mn in [(0x00, "OR"), (0x20, "AND"), (0x40, "EOR"), (0x60, "CMP"), (0x80, "ADC"), (0xA0, "SBC")]:
    op(base + 0x04, mn, "A_dp", 2, 3)
    op(base + 0x05, mn, "A_abs", 3, 4)
    op(base + 0x06, mn, "A_ix", 1, 3)
    op(base + 0x07, mn, "A_idpx", 2, 6)
    op(base + 0x08, mn, "A_imm", 2, 2)
    op(base + 0x09, mn, "dp_dp", 3, 6)
    op(base + 0x14, mn, "A_dpx", 2, 4)
    op(base + 0x15, mn, "A_absx", 3, 5)
    op(base + 0x16, mn, "A_absy", 3, 5)
    op(base + 0x17, mn, "A_idpy", 2, 6)
    op(base + 0x18, mn, "dp_imm", 3, 5)
    op(base + 0x19, mn, "ix_iy", 1, 5)

# bit ops on direct page: SET1/CLR1 and BBS/BBC for bits 0-7
for bit in range(8):
    op((bit << 5) | 0x02, "SET1", "dpbit%d" % bit, 2, 4)
    op((bit << 5) | 0x12, "CLR1", "dpbit%d" % bit, 2, 4)
    op((bit << 5) | 0x03, "BBS", "dpbit%d_rel" % bit, 3, 5)
    op((bit << 5) | 0x13, "BBC", "dpbit%d_rel" % bit, 3, 5)

for n in range(16):
    op((n << 4) | 0x01, "TCALL", "tcall%d" % n, 1, 8)

# branches
for code, mn in [(0x10, "BPL"), (0x30, "BMI"), (0x50, "BVC"), (0x70, "BVS"),
                 (0x90, "BCC"), (0xB0, "BCS"), (0xD0, "BNE"), (0xF0, "BEQ")]:
    op(code, mn, "rel", 2, 2)
op(0x2F, "BRA", "rel", 2, 4)

rest = [
    (0x00, "NOP", "imp", 1, 2), (0x0A, "OR1", "mbit", 3, 5), (0x0B, "ASL", "dp", 2, 4),
    (0x0C, "ASL", "abs", 3, 5), (0x0D, "PUSH", "PSW", 1, 4), (0x0E, "TSET1", "abs", 3, 6),
    (0x0F, "BRK", "imp", 1, 8), (0x1A, "DECW", "dp", 2, 6), (0x1B, "ASL", "dpx", 2, 5),
    (0x1C, "ASL", "A", 1, 2), (0x1D, "DEC", "X", 1, 2), (0x1E, "CMP", "X_abs", 3, 4),
    (0x1F, "JMP", "iabsx", 3, 6), (0x20, "CLRP", "imp", 1, 2), (0x2A, "OR1N", "mbit", 3, 5),
    (0x2B, "ROL", "dp", 2, 4), (0x2C, "ROL", "abs", 3, 5), (0x2D, "PUSH", "A", 1, 4),
    (0x2E, "CBNE", "dp_rel", 3, 5), (0x3A, "INCW", "dp", 2, 6), (0x3B, "ROL", "dpx", 2, 5),
    (0x3C, "ROL", "A", 1, 2), (0x3D, "INC", "X", 1, 2), (0x3E, "CMP", "X_dp", 2, 3),
    (0x3F, "CALL", "abs", 3, 8), (0x40, "SETP", "imp", 1, 2), (0x4A, "AND1", "mbit", 3, 4),
    (0x4B, "LSR", "dp", 2, 4), (0x4C, "LSR", "abs", 3, 5), (0x4D, "PUSH", "X", 1, 4),
    (0x4E, "TCLR1", "abs", 3, 6), (0x4F, "PCALL", "upage", 2, 6), (0x5A, "CMPW", "dp", 2, 4),
    (0x5B, "LSR", "dpx", 2, 5), (0x5C, "LSR", "A", 1, 2), (0x5D, "MOV", "X_A", 1, 2),
    (0x5E, "CMP", "Y_abs", 3, 4), (0x5F, "JMP", "abs", 3, 3), (0x60, "CLRC", "imp", 1, 2),
    (0x6A, "AND1N", "mbit", 3, 4), (0x6B, "ROR", "dp", 2, 4), (0x6C, "ROR", "abs", 3, 5),
    (0x6D, "PUSH", "Y", 1, 4), (0x6E, "DBNZ", "dp_rel", 3, 5), (0x6F, "RET", "imp", 1, 5),
    (0x7A, "ADDW", "dp", 2, 5), (0x7B, "ROR", "dpx", 2, 5), (0x7C, "ROR", "A", 1, 2),
    (0x7D, "MOV", "A_X", 1, 2), (0x7E, "CMP", "Y_dp", 2, 3), (0x7F, "RETI", "imp", 1, 6),
    (0x80, "SETC", "imp", 1, 2), (0x8A, "EOR1", "mbit", 3, 5), (0x8B, "DEC", "dp", 2, 4),
    (0x8C, "DEC", "abs", 3, 5), (0x8D, "MOV", "Y_imm", 2, 2), (0x8E, "POP", "PSW", 1, 4),
    (0x8F, "MOV", "dp_imm", 3, 5), (0x9A, "SUBW", "dp", 2, 5), (0x9B, "DEC", "dpx", 2, 5),
    (0x9C, "DEC", "A", 1, 2), (0x9D, "MOV", "X_SP", 1, 2), (0x9E, "DIV", "imp", 1, 12),
    (0x9F, "XCN", "imp", 1, 5), (0xA0, "EI", "imp", 1, 3), (0xAA, "MOV1", "C_mbit", 3, 4),
    (0xAB, "INC", "dp", 2, 4), (0xAC, "INC", "abs", 3, 5), (0xAD, "CMP", "Y_imm", 2, 2),
    (0xAE, "POP", "A", 1, 4), (0xAF, "MOV", "ixinc_A", 1, 4), (0xBA, "MOVW", "YA_dp", 2, 5),
    (0xBB, "INC", "dpx", 2, 5), (0xBC, "INC", "A", 1, 2), (0xBD, "MOV", "SP_X", 1, 2),
    (0xBE, "DAS", "imp", 1, 3), (0xBF, "MOV", "A_ixinc", 1, 4), (0xC0, "DI", "imp", 1, 3),
    (0xC4, "MOV", "dp_A", 2, 4), (0xC5, "MOV", "abs_A", 3, 5), (0xC6, "MOV", "ix_A", 1, 4),
    (0xC7, "MOV", "idpx_A", 2, 7), (0xC8, "CMP", "X_imm", 2, 2), (0xC9, "MOV", "abs_X", 3, 5),
    (0xCA, "MOV1", "mbit_C", 3, 6), (0xCB, "MOV", "dp_Y", 2, 4), (0xCC, "MOV", "abs_Y", 3, 5),
    (0xCD, "MOV", "X_imm", 2, 2), (0xCE, "POP", "X", 1, 4), (0xCF, "MUL", "imp", 1, 9),
    (0xD4, "MOV", "dpx_A", 2, 5), (0xD5, "MOV", "absx_A", 3, 6), (0xD6, "MOV", "absy_A", 3, 6),
    (0xD7, "MOV", "idpy_A", 2, 7), (0xD8, "MOV", "dp_X", 2, 4), (0xD9, "MOV", "dpy_X", 2, 5),
    (0xDA, "MOVW", "dp_YA", 2, 5), (0xDB, "MOV", "dpx_Y", 2, 5), (0xDC, "DEC", "Y", 1, 2),
    (0xDD, "MOV", "A_Y", 1, 2), (0xDE, "CBNE", "dpx_rel", 3, 6), (0xDF, "DAA", "imp", 1, 3),
    (0xE0, "CLRV", "imp", 1, 2), (0xE4, "MOV", "A_dp", 2, 3), (0xE5, "MOV", "A_abs", 3, 4),
    (0xE6, "MOV", "A_ix", 1, 3), (0xE7, "MOV", "A_idpx", 2, 6), (0xE8, "MOV", "A_imm", 2, 2),
    (0xE9, "MOV", "X_abs", 3, 4), (0xEA, "NOT1", "mbit", 3, 5), (0xEB, "MOV", "Y_dp", 2, 3),
    (0xEC, "MOV", "Y_abs", 3, 4), (0xED, "NOTC", "imp", 1, 3), (0xEE, "POP", "Y", 1, 4),
    (0xEF, "SLEEP", "imp", 1, 3), (0xF4, "MOV", "A_dpx", 2, 4), (0xF5, "MOV", "A_absx", 3, 5),
    (0xF6, "MOV", "A_absy", 3, 5), (0xF7, "MOV", "A_idpy", 2, 6), (0xF8, "MOV", "X_dp", 2, 3),
    (0xF9, "MOV", "X_dpy", 2, 4), (0xFA, "MOV", "dp_dp", 3, 5), (0xFB, "MOV", "Y_dpx", 2, 4),
    (0xFC, "INC", "Y", 1, 2), (0xFD, "MOV", "Y_A", 1, 2), (0xFE, "DBNZ", "Y_rel", 2, 4),
    (0xFF, "STOP", "imp", 1, 3),
]
for r in rest:
    op(*r)

assert len(OPS) == 256, (len(OPS), sorted(set(range(256)) - set(OPS)))
