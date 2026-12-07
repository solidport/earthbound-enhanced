#!/bin/bash
# Build the native Wii U app on your PC (run inside the devkitPro MSYS2 shell).
#
#   cd /path/to/your/folder && ./build_wiiu_native.sh
#
# Uses repo/ (the project source), rom/ (your ROM) and native-gen/ (game code
# made from your ROM by ebtranslate; it stays on your PC). Output: earthbound-enhanced.wuhb in this folder.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
mkdir -p logs
echo "== EarthBound native Wii U build  $(date)"

if [ -z "$DEVKITPRO" ]; then DEVKITPRO=/opt/devkitpro; fi
export DEVKITPRO DEVKITPPC="$DEVKITPRO/devkitPPC"
for need in "$DEVKITPRO/cmake/WiiU.cmake" "$DEVKITPRO/portlibs/wiiu/lib/libSDL2.a"; do
  if [ ! -e "$need" ]; then
    echo "MISSING: $need"
    echo "Install the Wii U tools first (in this shell):"
    echo "  pacman -S --needed wiiu-dev wiiu-sdl2 wiiu-cmake"
    exit 1
  fi
done
command -v cmake >/dev/null || { echo "MISSING: cmake. Run: pacman -S --needed cmake make"; exit 1; }
# game code: made from your ROM by ebtranslate (from the Windows/Linux release
# ZIP, or built from repo/native/translator) unless native-gen/ already exists
if [ ! -f native-gen/dispatch.c ] || [ -n "$EB_RETRANSLATE" ]; then
  TR=""
  for t in ./ebtranslate.exe ./ebtranslate "$(command -v ebtranslate 2>/dev/null)"; do [ -n "$t" ] && [ -x "$t" ] && TR="$t" && break; done
  ROM="$(ls rom/*.sfc rom/*.SFC 2>/dev/null | head -1)"
  [ -n "$TR" ] || { echo "MISSING: ebtranslate (put ebtranslate.exe from the Windows release ZIP here)"; exit 1; }
  [ -n "$ROM" ] || { echo "MISSING: your ROM in rom/ (EarthBound USA .sfc)"; exit 1; }
  echo "== translating the game code from $ROM"
  mkdir -p native-gen
  "$TR" "$ROM" repo/data/codemap.bin native-gen
fi

cmake -S repo -B build-wiiu -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/WiiU.cmake" \
  -DEB_NATIVE_GEN="$HERE/native-gen" -DCMAKE_BUILD_TYPE=Release
cmake --build build-wiiu --parallel 4 --target earthbound-enhanced_wuhb || cmake --build build-wiiu --parallel 4
cp build-wiiu/earthbound-enhanced.wuhb "$HERE/earthbound-enhanced.wuhb"
mkdir -p "$HERE/modules"
cp build-wiiu/modules/engine.elf build-wiiu/modules/game.elf "$HERE/modules/"
ls -l "$HERE/modules"
# optional test apps (never needed to play): list targets in build_extra.txt
[ -z "$EB_EXTRA" ] && [ -f build_extra.txt ] && EB_EXTRA="$(grep -v '^#' build_extra.txt | tr '\n' ' ' | xargs)"
if [ -n "$EB_EXTRA" ]; then
  cmake --build build-wiiu --parallel 4 --target $EB_EXTRA && echo "== extra targets built: $EB_EXTRA"
fi
echo
echo "== Done: $HERE/earthbound-enhanced.wuhb"
echo "Copy it and modules/ to SD:/wiiu/apps/earthbound-enhanced/, or run ebpatch."
