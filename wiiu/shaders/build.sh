#!/bin/sh
# Assembles the Wii U GPU shaders into frontend/shaders/*.inc (committed, so
# the normal build needs no extra tools).
#
# Needs latte-assembler from decaf-emu (https://github.com/decaf-emu/decaf-emu,
# tools/latte-assembler; the tool SDL's own Wii U shaders are built with).
# Note: its comment parser expects the ';' that its grammar strips from a
# comment, so "; $NAME = value" register settings are ignored unless
# tools/latte-assembler/src/gfd.cpp parseComment() puts the ';' back (a
# one-line patch). Checked: with it, SDL's textureShader assembles to the
# exact bytes SDL ships.
#   LATTE=/path/to/latte-assembler wiiu/shaders/build.sh
set -e
cd "$(dirname "$0")"
LATTE=${LATTE:-latte-assembler}
OUT=../../frontend/shaders
mkdir -p "$OUT"
for s in world; do
    "$LATTE" assemble --vsh=$s.vsh --psh=$s.psh /tmp/$s.gsh
    {
        echo "/* $s.vsh + $s.psh, assembled by wiiu/shaders/build.sh: do not edit */"
        echo "static const unsigned char ${s}_gsh[] __attribute__((aligned(64))) = {"
        od -An -v -tx1 /tmp/$s.gsh | sed 's/ \([0-9a-f][0-9a-f]\)/0x\1,/g; s/^/   /'
        echo "};"
    } > "$OUT/${s}_gsh.inc"
    echo "$s: $(wc -c < /tmp/$s.gsh) bytes"
done
