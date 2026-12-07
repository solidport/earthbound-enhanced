"""65816 opcode table: opcode -> (mnemonic, addressing mode).

Modes:
  imp acc immM immX imm8 dp dpx dpy idp idpx idpy ildp ildpy sr isry
  abs absx absy long longx rel8 rel16 ind indx indl mv pea pei per
"""

_T = {}

def _add(op, mn, mode):
    _T[op] = (mn, mode)

# ALU group: ORA AND EOR ADC STA LDA CMP SBC share the same mode layout
_alu = [("ORA", 0x00), ("AND", 0x20), ("EOR", 0x40), ("ADC", 0x60),
        ("STA", 0x80), ("LDA", 0xA0), ("CMP", 0xC0), ("SBC", 0xE0)]
_alu_modes = {0x01: "idpx", 0x03: "sr", 0x05: "dp", 0x07: "ildp", 0x09: "immM",
              0x0D: "abs", 0x0F: "long", 0x11: "idpy", 0x12: "idp", 0x13: "isry",
              0x15: "dpx", 0x17: "ildpy", 0x19: "absy", 0x1D: "absx", 0x1F: "longx"}
for mn, base in _alu:
    for lo, mode in _alu_modes.items():
        if mn == "STA" and mode == "immM":
            continue
        _add(base + lo, mn, mode)
_add(0x89, "BIT", "immM")

# shifts / inc / dec
for mn, base in [("ASL", 0x00), ("ROL", 0x20), ("LSR", 0x40), ("ROR", 0x60)]:
    _add(base + 0x06, mn, "dp"); _add(base + 0x0A, mn, "acc"); _add(base + 0x0E, mn, "abs")
    _add(base + 0x16, mn, "dpx"); _add(base + 0x1E, mn, "absx")
_add(0xE6, "INC", "dp"); _add(0xEE, "INC", "abs"); _add(0xF6, "INC", "dpx"); _add(0xFE, "INC", "absx"); _add(0x1A, "INC", "acc")
_add(0xC6, "DEC", "dp"); _add(0xCE, "DEC", "abs"); _add(0xD6, "DEC", "dpx"); _add(0xDE, "DEC", "absx"); _add(0x3A, "DEC", "acc")

# BIT, TSB, TRB
_add(0x24, "BIT", "dp"); _add(0x2C, "BIT", "abs"); _add(0x34, "BIT", "dpx"); _add(0x3C, "BIT", "absx")
_add(0x04, "TSB", "dp"); _add(0x0C, "TSB", "abs"); _add(0x14, "TRB", "dp"); _add(0x1C, "TRB", "abs")

# loads / stores of index registers, STZ
_add(0xA2, "LDX", "immX"); _add(0xA6, "LDX", "dp"); _add(0xAE, "LDX", "abs"); _add(0xB6, "LDX", "dpy"); _add(0xBE, "LDX", "absy")
_add(0xA0, "LDY", "immX"); _add(0xA4, "LDY", "dp"); _add(0xAC, "LDY", "abs"); _add(0xB4, "LDY", "dpx"); _add(0xBC, "LDY", "absx")
_add(0x86, "STX", "dp"); _add(0x8E, "STX", "abs"); _add(0x96, "STX", "dpy")
_add(0x84, "STY", "dp"); _add(0x8C, "STY", "abs"); _add(0x94, "STY", "dpx")
_add(0x64, "STZ", "dp"); _add(0x74, "STZ", "dpx"); _add(0x9C, "STZ", "abs"); _add(0x9E, "STZ", "absx")
_add(0xE0, "CPX", "immX"); _add(0xE4, "CPX", "dp"); _add(0xEC, "CPX", "abs")
_add(0xC0, "CPY", "immX"); _add(0xC4, "CPY", "dp"); _add(0xCC, "CPY", "abs")

# branches
for op, mn in [(0x10, "BPL"), (0x30, "BMI"), (0x50, "BVC"), (0x70, "BVS"), (0x90, "BCC"),
               (0xB0, "BCS"), (0xD0, "BNE"), (0xF0, "BEQ"), (0x80, "BRA")]:
    _add(op, mn, "rel8")
_add(0x82, "BRL", "rel16")

# jumps / calls / returns
_add(0x4C, "JMP", "abs"); _add(0x5C, "JML", "long"); _add(0x6C, "JMP", "ind"); _add(0x7C, "JMP", "indx")
_add(0xDC, "JML", "indl"); _add(0x20, "JSR", "abs"); _add(0x22, "JSL", "long"); _add(0xFC, "JSR", "indx")
_add(0x60, "RTS", "imp"); _add(0x6B, "RTL", "imp"); _add(0x40, "RTI", "imp")

# implied
for op, mn in [(0x18, "CLC"), (0x38, "SEC"), (0x58, "CLI"), (0x78, "SEI"), (0xB8, "CLV"), (0xD8, "CLD"),
               (0xF8, "SED"), (0xAA, "TAX"), (0xA8, "TAY"), (0x8A, "TXA"), (0x98, "TYA"), (0x9A, "TXS"),
               (0xBA, "TSX"), (0x9B, "TXY"), (0xBB, "TYX"), (0x5B, "TCD"), (0x7B, "TDC"), (0x1B, "TCS"),
               (0x3B, "TSC"), (0xE8, "INX"), (0xC8, "INY"), (0xCA, "DEX"), (0x88, "DEY"), (0xEB, "XBA"),
               (0xFB, "XCE"), (0xEA, "NOP"), (0x48, "PHA"), (0x68, "PLA"), (0xDA, "PHX"), (0xFA, "PLX"),
               (0x5A, "PHY"), (0x7A, "PLY"), (0x08, "PHP"), (0x28, "PLP"), (0x8B, "PHB"), (0xAB, "PLB"),
               (0x0B, "PHD"), (0x2B, "PLD"), (0x4B, "PHK"), (0xCB, "WAI"), (0xDB, "STP")]:
    _add(op, mn, "imp")
_add(0xC2, "REP", "imm8"); _add(0xE2, "SEP", "imm8"); _add(0x00, "BRK", "imm8"); _add(0x02, "COP", "imm8")
_add(0x42, "WDM", "imm8")
_add(0x54, "MVN", "mv"); _add(0x44, "MVP", "mv")
_add(0xF4, "PEA", "pea"); _add(0xD4, "PEI", "pei"); _add(0x62, "PER", "per")

OPS = _T
assert len(OPS) == 256, len(OPS)

# operand length in bytes (immediates depend on M/X, resolved from the code map)
MODE_LEN = {"imp": 0, "acc": 0, "imm8": 1, "dp": 1, "dpx": 1, "dpy": 1, "idp": 1, "idpx": 1,
            "idpy": 1, "ildp": 1, "ildpy": 1, "sr": 1, "isry": 1, "abs": 2, "absx": 2, "absy": 2,
            "long": 3, "longx": 3, "rel8": 1, "rel16": 2, "ind": 2, "indx": 2, "indl": 2, "mv": 2,
            "pea": 2, "pei": 1, "per": 2}
