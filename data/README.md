# data/

`codemap.bin`: where EarthBound's instructions are, for the translator.

It lists instruction start addresses and lengths, routine entry points
(ebsrc's global labels) and one routine name. It contains **no bytes of the
game**: no opcodes, operands, graphics, text or data. Together with the
player's own ROM it lets the translator (`native/translator`) produce the game
code without Python, the ebsrc sources or an assembler.

Made from the ebsrc disassembly (Herringway and contributors) by
`tools/native/export_codemap.py`; see docs/NATIVE.md.

The translator also changes a handful of the game's instructions for
Enhanced features (levels past 99 in New Game+; `LEVEL_CHANGES` in
`native/translator/recomp65.c`), each checked against the bytes the USA ROM
has there first. Those addresses live in the translator, not here.
