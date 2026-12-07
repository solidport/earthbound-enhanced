cmake_minimum_required(VERSION 3.16)
project(earthbound_wiiu C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Code shared by the game, the patcher and the tests. No game data.
if(CMAKE_SYSTEM_NAME STREQUAL "CafeOS" OR WIIU OR NINTENDO_WIIU)
    set(EB_WIIU ON)
endif()

# Development-only reference core reference core used to verify the native port.
# Never built into shipped Wii U / release binaries.
if(NOT EB_WIIU)
    include(cmake/reference core_core.cmake)
    add_library(ebcore_ref STATIC core/ebcore_reference core.cpp)
    target_include_directories(ebcore_ref PUBLIC core)
    target_link_libraries(ebcore_ref PUBLIC reference core_core)
    set_target_properties(ebcore_ref PROPERTIES CXX_STANDARD 17)
endif()

# Native game: translated code is generated locally from the user's ROM
# (tools/native) and passed in with -DEB_NATIVE_GEN=<dir>. Never committed.
set(EB_NATIVE_GEN "" CACHE PATH "Directory with generated native game code")
if(EB_NATIVE_GEN)
    file(GLOB EB_GEN_SOURCES ${EB_NATIVE_GEN}/*.c)
    add_library(ebgame STATIC ${EB_GEN_SOURCES} native/runtime/snes_hw.c native/runtime/ppu_render.c native/runtime/widescreen.c native/runtime/spc.c native/runtime/dsp.c)
    target_include_directories(ebgame PUBLIC native/runtime ${EB_NATIVE_GEN})
    # generated code is huge and goto-heavy: favour build time over warnings
    target_compile_options(ebgame PRIVATE -O2 -w)
    if(EB_TRACE)
        target_compile_definitions(ebgame PUBLIC EB_TRACE)
    endif()
endif()

add_library(ebcommon STATIC common/sha1.c common/rominfo.c common/randomizer.c)
target_include_directories(ebcommon PUBLIC common)

if(EB_WIIU)
    # ---- Wii U (devkitPro + wut toolchain + wiiu-sdl2) -------------------
    find_package(SDL2 REQUIRED)

    # The native game: needs code generated from the user's ROM
    # (-DEB_NATIVE_GEN=<dir>, see docs/NATIVE.md). CI builds it against a
    # stub to check that everything compiles; that build is never shipped.
    if(EB_NATIVE_GEN)
        add_executable(earthbound-enhanced frontend/main_native.c frontend/enhanced.c frontend/log.c)
        target_include_directories(earthbound-enhanced PRIVATE frontend)
        target_link_libraries(earthbound-enhanced PRIVATE ebgame ebcommon)
        if(TARGET SDL2::SDL2main)
            target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2main)
        endif()
        if(TARGET SDL2::SDL2)
            target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2)
        else()
            target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2-static)
        endif()
        target_compile_options(earthbound-enhanced PRIVATE -Wall -O2)
        wut_create_rpx(earthbound-enhanced)
        wut_create_wuhb(earthbound-enhanced
            NAME "EarthBound Enhanced"
            SHORTNAME "EarthBound+"
            AUTHOR "solidport")
    endif()

    # Feasibility test for loading separately built modules (engine/game split)
    add_executable(ebspiketest wiiu/spike/main.c wiiu/spike/modload.c)
    target_compile_options(ebspiketest PRIVATE -Wall -O2)
    wut_create_rpx(ebspiketest)
    wut_create_wuhb(ebspiketest NAME "EB+ Module Test" SHORTNAME "EB+ Test" AUTHOR "solidport")
    add_executable(ebspike_rpl wiiu/spike/ebspike_rpl.c)
    set_target_properties(ebspike_rpl PROPERTIES OUTPUT_NAME ebspike)
    wut_add_exports(ebspike_rpl wiiu/spike/ebspike.def)
    wut_create_rpl(ebspike_rpl)
    # relocatable test module for our own loader
    add_library(testmod_obj OBJECT wiiu/spike/testmod.c)
    target_compile_options(testmod_obj PRIVATE -O2 -mlongcall -msdata=none -G 0 -fno-common)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/testmod.elf
        COMMAND ${CMAKE_C_COMPILER} -nostdlib -r -o ${CMAKE_BINARY_DIR}/testmod.elf $<TARGET_OBJECTS:testmod_obj>
        DEPENDS testmod_obj $<TARGET_OBJECTS:testmod_obj> COMMAND_EXPAND_LISTS)
    add_custom_target(testmod DEPENDS ${CMAKE_BINARY_DIR}/testmod.elf)

    # M0 controller/ROM diagnostics, kept as a separate app for testing
    add_executable(earthbound-diag wiiu/main.c wiiu/log.c)
    target_link_libraries(earthbound-diag PRIVATE ebcommon)
    target_compile_options(earthbound-diag PRIVATE -Wall -O2)
    wut_create_rpx(earthbound-diag)
    wut_create_wuhb(earthbound-diag
        NAME "EarthBound Enhanced Diagnostics"
        SHORTNAME "EB+ Diagnostics"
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

    if(EB_NATIVE_GEN)
        add_executable(nativetest native/test/nativetest.c frontend/enhanced.c)
        target_include_directories(nativetest PRIVATE frontend)
        target_link_libraries(nativetest PRIVATE ebgame ebcore_ref ebcommon)
        target_compile_definitions(nativetest PRIVATE EB_TRACE)
        target_link_libraries(nativetest PRIVATE m)
        add_executable(widetest native/test/widetest.c)
        target_link_libraries(widetest PRIVATE ebgame ebcommon m)
    endif()

    add_executable(coretest tools/coretest/coretest.c)
    target_link_libraries(coretest PRIVATE ebcore_ref ebcommon)

endif()
