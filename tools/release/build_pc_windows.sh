#!/bin/sh
# Builds the PC game for Windows x64 (mingw-w64 + the official SDL2 mingw
# development package). Output: out/earthbound-enhanced.exe + out/SDL2.dll
set -e
SDLV=2.30.9
curl -fsSL -o /tmp/sdl2.tgz "https://github.com/libsdl-org/SDL/releases/download/release-$SDLV/SDL2-devel-$SDLV-mingw.tar.gz"
tar -xzf /tmp/sdl2.tgz -C /tmp
SDL=/tmp/SDL2-$SDLV/x86_64-w64-mingw32
cmake -S . -B build-win64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake \
      -DSDL2_DIR=$SDL/lib/cmake/SDL2 -DCMAKE_PREFIX_PATH=$SDL
cmake --build build-win64 --parallel --target earthbound-enhanced
mkdir -p out
cp build-win64/earthbound-enhanced.exe out/
cp $SDL/bin/SDL2.dll out/
