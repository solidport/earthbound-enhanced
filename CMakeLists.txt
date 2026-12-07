cmake_minimum_required(VERSION 3.16)
project(earthbound_wiiu C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Code shared by the game, the patcher and the tests. No game data.
if(CMAKE_SYSTEM_NAME STREQUAL "CafeOS" OR WIIU OR NINTENDO_WIIU)
    set(EB_WIIU ON)
endif()

# Development-only reference core (Snes9x) used to verify the native port.
# Never built into shipped Wii U / release binaries.
if(NOT EB_WIIU)
    include(cmake/snes9x_core.cmake)
    add_library(ebcore_ref STATIC core/ebcore_snes9x.cpp)
    target_include_directories(ebcore_ref PUBLIC core)
    target_link_libraries(ebcore_ref PUBLIC snes9x_core)
    set_target_properties(ebcore_ref PROPERTIES CXX_STANDARD 17)
endif()

add_library(ebcommon STATIC common/sha1.c common/rominfo.c common/randomizer.c)
target_include_directories(ebcommon PUBLIC common)

if(EB_WIIU)
    # ---- Wii U (devkitPro + wut toolchain + wiiu-sdl2) -------------------
    find_package(SDL2 REQUIRED)

    # The native game target arrives with the translator (see docs/NATIVE.md).
    # The Snes9x proof-of-concept build lives on the poc-snes9x branch.

    # M0 controller/ROM diagnostics, kept as a separate app for testing
    add_executable(earthbound-diag wiiu/main.c wiiu/log.c)
    target_link_libraries(earthbound-diag PRIVATE ebcommon)
    target_compile_options(earthbound-diag PRIVATE -Wall -O2)
    wut_create_rpx(earthbound-diag)
    wut_create_wuhb(earthbound-diag
        NAME "EarthBound Diagnostics"
        SHORTNAME "EB Diagnostics"
        AUTHOR "solidport")
else()
    # ---- Host: patcher + tests (Windows, Linux, macOS) -------------------
    if(NOT MSVC)
        add_compile_options(-Wall -Wextra -O2)
    endif()

    add_executable(ebpatch tools/patcher/patcher.c)
    target_link_libraries(ebpatch PRIVATE ebcommon)

    enable_testing()
    add_executable(test_common tests/test_common.c)
    target_link_libraries(test_common PRIVATE ebcommon)
    add_test(NAME common COMMAND test_common)

    add_executable(coretest tools/coretest/coretest.c)
    target_link_libraries(coretest PRIVATE ebcore_ref ebcommon)

endif()
