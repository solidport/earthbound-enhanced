#!/bin/sh
# Rebuild EarthBound from the ebsrc disassembly using the user's ROM, verify it
# is byte-identical, and produce the debug map the native translator uses.
#
#   tools/native/build_ebsrc.sh <rom.sfc> <work-dir>
#
# Needs: git, python3 + PyYAML, cc65 V2.19 (ca65/ld65 on PATH).
# Everything generated stays in <work-dir> on your machine; nothing derived
# from the ROM is ever committed or uploaded.
set -e
ROM="$1"; WORK="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
EBSRC_REV="${EBSRC_REV:-master}"
mkdir -p "$WORK"
[ -d "$WORK/ebsrc" ] || git clone --depth 1 --branch "$EBSRC_REV" https://github.com/Herringway/ebsrc "$WORK/ebsrc"
cd "$WORK/ebsrc"
rm -rf build && mkdir -p build/US
python3 "$HERE/ebsrc_extract.py" . "$ROM" build
for f in src/bankconfig/US/*.asm; do
  b=$(basename "$f" .asm)
  ca65 -g -t none --cpu 65816 --include-dir src --include-dir include \
       --include-dir build --bin-include-dir build -D USA -o "build/US/$b.o" "$f"
done
ld65 -C snes.cfg --dbgfile build/earthbound.dbg -o build/earthbound.sfc build/US/*.o
SUM=$(sha1sum build/earthbound.sfc | cut -c1-40)
if [ "$SUM" != "d67a8ef36ef616bc39306aa1b486e1bd3047815a" ]; then
  echo "MISMATCH: rebuilt ROM is $SUM"; exit 1
fi
echo "rebuilt ROM matches your cartridge byte for byte"
python3 "$HERE/codemap.py" . build/earthbound.dbg "$ROM" build/codemap.tsv
python3 "$HERE/recomp65.py" "$ROM" build/codemap.tsv build/earthbound.dbg build/native-gen
python3 "$HERE/recomp_spc.py" "$ROM" build/native-gen
