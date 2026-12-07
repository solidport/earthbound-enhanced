#!/bin/bash
# Build the native Wii U app on your PC (run inside the devkitPro MSYS2 shell).
#
#   cd /path/to/your/folder && ./build_wiiu_native.sh
#
# Uses repo/ (the project source) and native-gen/ (game code generated from
# your ROM; it stays on your PC). Output: earthbound-wiiu.wuhb in this folder.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"
LOG="$HERE/logs/build-wiiu.log"
mkdir -p logs
exec > >(tee "$LOG") 2>&1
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
[ -f native-gen/dispatch.c ] || { echo "MISSING: native-gen/ (game code). Ask Claude to generate it."; exit 1; }

cmake -S repo -B build-wiiu -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/WiiU.cmake" \
  -DEB_NATIVE_GEN="$HERE/native-gen" -DCMAKE_BUILD_TYPE=Release
cmake --build build-wiiu --parallel 4 --target earthbound-wiiu_wuhb || cmake --build build-wiiu --parallel 4
cp build-wiiu/earthbound-wiiu.wuhb "$HERE/earthbound-wiiu.wuhb"
echo
echo "== Done: $HERE/earthbound-wiiu.wuhb"
echo "Copy it to SD:/wiiu/apps/earthbound-wiiu/ (replace the old one), or run ebpatch."
