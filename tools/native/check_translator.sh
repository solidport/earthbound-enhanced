#!/bin/sh
# Developer check: the C translator must produce exactly what the Python one
# does. Needs your ROM and an ebsrc debug build (build_ebsrc.sh).
#   tools/native/check_translator.sh <rom.sfc> <ebsrc-dir> <ebtranslate>
set -e
ROM="$1"; EB="$2"; TR="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
T=$(mktemp -d)
python3 "$HERE/codemap.py" "$EB" "$EB/build/earthbound.dbg" "$ROM" "$T/cm.tsv" >/dev/null
python3 "$HERE/export_codemap.py" "$ROM" "$T/cm.tsv" "$EB/build/earthbound.dbg" "$T/codemap.bin"
cmp "$T/codemap.bin" "$HERE/../../data/codemap.bin" && echo "data/codemap.bin is up to date"
mkdir "$T/py" "$T/c"
python3 "$HERE/recomp65.py" "$ROM" "$T/cm.tsv" "$EB/build/earthbound.dbg" "$T/py" >/dev/null
python3 "$HERE/recomp_spc.py" "$ROM" "$T/py" >/dev/null
"$TR" "$ROM" "$T/codemap.bin" "$T/c" >/dev/null
diff -r "$T/py" "$T/c" && echo "C translator output is identical to the Python translator"
rm -rf "$T"
