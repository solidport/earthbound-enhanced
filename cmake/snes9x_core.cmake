# Builds the Snes9x libretro core (external/snes9x, git submodule) as a static
# library. Snes9x is licensed for non-commercial use only; see
# external/snes9x/LICENSE. This project is non-commercial.

set(S9X ${CMAKE_SOURCE_DIR}/external/snes9x)
if(NOT EXISTS ${S9X}/libretro/libretro.cpp)
    message(FATAL_ERROR "external/snes9x is missing. Run: git submodule update --init")
endif()

set(S9X_SOURCES
    apu/apu.cpp apu/bapu/dsp/sdsp.cpp apu/bapu/smp/smp.cpp apu/bapu/smp/smp_state.cpp
    bsx.cpp c4.cpp c4emu.cpp cheats.cpp cheats2.cpp clip.cpp conffile.cpp controls.cpp
    cpu.cpp cpuexec.cpp cpuops.cpp crosshairs.cpp dma.cpp dsp.cpp dsp1.cpp dsp2.cpp
    dsp3.cpp dsp4.cpp fxinst.cpp fxemu.cpp gfx.cpp globals.cpp memmap.cpp obc1.cpp
    msu1.cpp ppu.cpp stream.cpp sa1.cpp sa1cpu.cpp screenshot.cpp sdd1.cpp sdd1emu.cpp
    seta.cpp seta010.cpp seta011.cpp seta018.cpp snapshot.cpp snes9x.cpp spc7110.cpp
    srtc.cpp tile.cpp tileimpl-n1x1.cpp tileimpl-n2x1.cpp tileimpl-h2x1.cpp sha256.cpp
    bml.cpp movie.cpp fscompat.cpp libretro/libretro.cpp filter/snes_ntsc.c)
list(TRANSFORM S9X_SOURCES PREPEND ${S9X}/)

add_library(snes9x_core STATIC ${S9X_SOURCES})
target_include_directories(snes9x_core
    PUBLIC  ${S9X}/libretro
    PRIVATE ${S9X}/libretro/libretro-common/include ${S9X} ${S9X}/apu ${S9X}/apu/bapu)
target_compile_definitions(snes9x_core PRIVATE
    RIGHTSHIFT_IS_SAR __LIBRETRO__ HAVE_STDINT_H HAVE_STRINGS_H)
set_target_properties(snes9x_core PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(snes9x_core PRIVATE -O2 -fno-rtti -w)

if(EB_WIIU)
    # Same flags upstream uses for its Wii U build (big-endian PowerPC)
    target_compile_definitions(snes9x_core PRIVATE BLARGG_BIG_ENDIAN=1 __ppc__)
endif()
