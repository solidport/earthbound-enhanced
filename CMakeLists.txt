cmake_minimum_required(VERSION 3.16)
project(earthbound_wiiu C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Code shared by the game, the patcher and the tests. No game data.
add_library(ebcommon STATIC common/sha1.c common/rominfo.c common/randomizer.c)
target_include_directories(ebcommon PUBLIC common)

if(CMAKE_SYSTEM_NAME STREQUAL "CafeOS" OR WIIU OR NINTENDO_WIIU)
    # ---- Wii U (devkitPro + wut toolchain) -------------------------------
    add_executable(earthbound-wiiu wiiu/main.c wiiu/log.c)
    target_link_libraries(earthbound-wiiu PRIVATE ebcommon)
    target_compile_options(earthbound-wiiu PRIVATE -Wall -Wextra -O2)

    wut_create_rpx(earthbound-wiiu)
    wut_create_wuhb(earthbound-wiiu
        NAME "EarthBound (Enhanced)"
        SHORTNAME "EarthBound"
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
endif()
