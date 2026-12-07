#!/bin/bash
# Bring devkitPro's MSYS2 fully up to date and make sure the Wii U build tools work.
echo "== devkitPro dependency setup  $(date)"
pacman -Syu --noconfirm
pacman -Syu --noconfirm          # second pass after core packages update
pacman -S --noconfirm --needed jsoncpp cmake make wiiu-dev wiiu-sdl2 wiiu-cmake wiiu-curl
echo "== check"
cmake --version || { echo "cmake still broken; libraries it is missing:"; ldd /usr/bin/cmake.exe | grep -i "not found"; exit 1; }
echo "== dependencies OK"
