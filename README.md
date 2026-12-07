# EarthBound Wii U (Enhanced)

An unofficial native port of EarthBound (SNES) for Wii U (Aroma), with an
optional Enhanced Mode, 3D view modes and an online shared world. PC, Linux
and Android builds follow.

**This repository contains no game data.** You need your own EarthBound (USA)
ROM (SHA-1 `d67a8ef36ef616bc39306aa1b486e1bd3047815a`). The `ebpatch` tool
verifies it and sets up your SD card. Not affiliated with Nintendo, APE or
HAL Laboratory. Not for sale.

## Status
Milestone **M0**: diagnostics app (ROM check + controller test + logging).
See [docs/ROADMAP.md](docs/ROADMAP.md) and [docs/TESTING.md](docs/TESTING.md).

## Building
- **Wii U**: devkitPro with `wiiu-dev`, then
  `cmake -S . -B build-wiiu -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake && cmake --build build-wiiu`
- **Patcher/tests (host)**: `cmake -S . -B build && cmake --build build && ctest --test-dir build`
- Every push builds both in GitHub Actions; artifacts are on the run page.

## Layout
```
common/          shared code (SHA-1, ROM identification, version)
wiiu/            Wii U app (wut)
tools/patcher/   ebpatch: verify ROM, prepare SD card
tests/           host tests
docs/            roadmap, online design, testing guide
```

## Credits
- ebsrc disassembly by Herringway and contributors (reference for M1+)
- wut / devkitPro, Aroma by Maschell
