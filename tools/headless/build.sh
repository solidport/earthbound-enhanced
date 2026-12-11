#!/bin/sh
# Builds the PC game against tools/headless/sdl_headless.c (no SDL needed).
# usage: tools/headless/build.sh <SDL2 include dir> <out binary>
set -e
R="$(cd "$(dirname "$0")/../.." && pwd)"
cmake -DIN="$R/data/codemap.bin" -DOUT="$2.codemap.c" -P "$R/cmake/embed_codemap.cmake"
cc -O2 -w -DEB_SELFBUILD $EB_CFLAGS -I"$1" -I"$R/frontend" -I"$R/common" -I"$R/native/runtime" -I"$R/native/translator" \
  "$R"/frontend/main_native.c "$R"/frontend/enhanced.c "$R"/frontend/looks.c "$R"/frontend/townmap.c "$R"/frontend/log.c "$R"/frontend/updater.c "$R"/frontend/gpu_wiiu.c "$R"/frontend/hwsnd_wiiu.c "$R"/frontend/selfbuild.c \
  "$R"/frontend/selfupdate.c "$R"/frontend/profiles.c "$R"/frontend/saves.c "$R"/frontend/online.c "$R"/frontend/inventory.c "$R"/frontend/walk3d.c "$R"/frontend/splash.c \
  "$R"/native/runtime/snes_hw.c "$R"/native/runtime/ppu_render.c "$R"/native/runtime/widescreen.c "$R"/native/runtime/view3d.c "$R"/native/runtime/spc.c \
  "$R"/native/runtime/dsp.c "$R"/native/runtime/dsp_hw.c "$R"/native/runtime/game_hooks.c "$R"/native/runtime/remote.c "$R"/native/runtime/jit_rt.c "$R"/native/runtime/jit_spc_rt.c "$R"/native/runtime/jit_spc.c \
  "$R"/native/translator/recomp65.c "$R"/native/translator/recomp_spc.c "$R"/native/translator/optables.c \
  "$R"/native/translator/sbuf.c "$R"/native/translator/mc.c "$R"/native/translator/mc_x64.c \
  "$R"/common/sha1.c "$R"/common/rominfo.c "$R"/common/randomizer.c "$R"/common/ngplus.c "$R"/common/levels.c "$R"/common/udp.c "$R"/common/netplay.c "$R"/common/lobby.c "$R"/common/eb_items.c \
  "$2.codemap.c" "$R"/tools/headless/sdl_headless.c -o "$2" -lm -lpthread
