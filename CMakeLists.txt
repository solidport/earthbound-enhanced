cmake_minimum_required(VERSION 3.16)
project(earthbound_wiiu C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Code shared by the game, the patcher and the tests. No game data.
if(CMAKE_SYSTEM_NAME STREQUAL "CafeOS" OR WIIU OR NINTENDO_WIIU)
    set(EB_WIIU ON)
endif()

# Game core (Snes9x interpreter for M1) behind core/ebcore.h
include(cmake/snes9x_core.cmake)
add_library(ebcore STATIC core/ebcore_snes9x.cpp)
target_include_directories(ebcore PUBLIC core)
target_link_libraries(ebcore PUBLIC snes9x_core)
set_target_properties(ebcore PROPERTIES CXX_STANDARD 17)

add_library(ebcommon STATIC common/sha1.c common/rominfo.c common/randomizer.c)
target_include_directories(ebcommon PUBLIC common)

if(EB_WIIU)
    # ---- Wii U (devkitPro + wut toolchain + wiiu-sdl2) -------------------
    find_package(SDL2 REQUIRED)

    # The game
    add_executable(earthbound-wiiu frontend/main_sdl.c frontend/log.c)
    target_include_directories(earthbound-wiiu PRIVATE frontend)
    target_link_libraries(earthbound-wiiu PRIVATE ebcore ebcommon)
    if(TARGET SDL2::SDL2main)
        target_link_libraries(earthbound-wiiu PRIVATE SDL2::SDL2main)
    endif()
    if(TARGET SDL2::SDL2)
        target_link_libraries(earthbound-wiiu PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(earthbound-wiiu PRIVATE SDL2::SDL2-static)
    endif()
    target_compile_options(earthbound-wiiu PRIVATE -Wall -O2)
    wut_create_rpx(earthbound-wiiu)
    wut_create_wuhb(earthbound-wiiu
        NAME "EarthBound (Enhanced)"
        SHORTNAME "EarthBound"
        AUTHOR "solidport")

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
    target_link_libraries(coretest PRIVATE ebcore ebcommon)

    # PC game (Windows/Linux) when SDL2 is available
    find_package(SDL2 QUIET)
    if(SDL2_FOUND)
        add_executable(earthbound frontend/main_sdl.c frontend/log.c)
        target_include_directories(earthbound PRIVATE frontend)
        target_link_libraries(earthbound PRIVATE ebcore ebcommon)
        if(TARGET SDL2::SDL2main)
            target_link_libraries(earthbound PRIVATE SDL2::SDL2main)
        endif()
        if(TARGET SDL2::SDL2)
            target_link_libraries(earthbound PRIVATE SDL2::SDL2)
        else()
            target_link_libraries(earthbound PRIVATE SDL2::SDL2-static)
        endif()
    else()
        message(STATUS "SDL2 not found: skipping the PC game build")
    endif()
endif()
