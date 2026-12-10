#!/bin/sh
# Developer check for the self-building engine: runs the game headless three
# ways and compares RAM, picture and sound after every frame:
#   C       game code from ebtranslate, compiled by GCC
#   x86-64  machine code built in memory (PC back end)
#   PowerPC machine code built in memory (Wii U back end) run by ppcsim
#   tools/native/check_machine_code.sh <rom.sfc> [save.srm] [frames]
set -e
ROM="$1"; SAVE="${2:--}"; FRAMES="${3:-3000}"
R="$(cd "$(dirname "$0")/../.." && pwd)"
T=$(mktemp -d)
cc -O2 -o "$T/ebtranslate" "$R"/native/translator/ebtranslate.c "$R"/native/translator/recomp65.c "$R"/native/translator/recomp_spc.c \
   "$R"/native/translator/optables.c "$R"/native/translator/sbuf.c
mkdir "$T/gen" && "$T/ebtranslate" "$ROM" "$R/data/codemap.bin" "$T/gen" >/dev/null
RT="$R/native/runtime/snes_hw.c $R/native/runtime/ppu_render.c $R/native/runtime/game_hooks.c $R/native/runtime/remote.c $R/native/runtime/widescreen.c $R/native/runtime/view3d.c $R/native/runtime/spc.c $R/native/runtime/dsp.c $R/common/rominfo.c $R/common/sha1.c $R/common/levels.c"
INC="-I$R/native/runtime -I$R/common -I$R/native/translator -I$R/native/test"
JIT="$R/native/runtime/jit_rt.c $R/native/runtime/jit_spc_rt.c $R/native/runtime/jit_spc.c $R/native/translator/recomp65.c $R/native/translator/recomp_spc.c $R/native/translator/optables.c $R/native/translator/sbuf.c $R/native/translator/mc.c"
cc -O2 -w $INC -I"$T/gen" $RT "$T"/gen/*.c "$R/native/test/jittest.c" -o "$T/c" -lm
cc -O2 -w $INC -DJIT -DEB_ENGINE_MODULE $RT $JIT "$R/native/translator/mc_x64.c" "$R/native/test/jittest.c" -o "$T/x64" -lm
cc -O2 -w $INC -DJIT -DJIT_PPC -DEB_ENGINE_MODULE $RT $JIT "$R/native/translator/mc_ppc.c" "$R/native/test/ppcsim.c" "$R/native/test/jittest.c" -o "$T/ppc" -lm
S="pulse:900:S,pulse:600:A,300:R,300:D,300:L,300:U,pulse:600:A,200:X,pulse:300:B,400:R,400:D,pulse:600:A,300:L"
"$T/c" "$ROM" "$SAVE" "$FRAMES" "$S" > "$T/c.txt"
"$T/x64" "$ROM" "$SAVE" "$FRAMES" "$S" "$R/data/codemap.bin" > "$T/x64.txt"
"$T/ppc" "$ROM" "$SAVE" "$FRAMES" "$S" "$R/data/codemap.bin" > "$T/ppc.txt"
cmp "$T/c.txt" "$T/x64.txt" && echo "x86-64 machine code: identical to the C game for $FRAMES frames"
cmp "$T/c.txt" "$T/ppc.txt" && echo "PowerPC machine code: identical to the C game for $FRAMES frames"
rm -rf "$T"
