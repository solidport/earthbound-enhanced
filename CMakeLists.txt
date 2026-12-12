cmake_minimum_required(VERSION 3.16)
project(earthbound_enhanced C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Code shared by the game, the patcher and the tests. No game data.
if(CMAKE_SYSTEM_NAME STREQUAL "CafeOS" OR WIIU OR NINTENDO_WIIU)
    set(EB_WIIU ON)
endif()


# Engine <-> game code interface version: a hash of the headers both sides
# compile against. The engine refuses game code built for another version.
set(EB_ABI_FILES native/runtime/cpu65.h native/runtime/spc_cpu.h native/runtime/snes_hw.h native/runtime/eb_game.h)
set(_abi "")
foreach(f ${EB_ABI_FILES})
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/${f} _c)
    string(REPLACE "\r" "" _c "${_c}")
    string(APPEND _abi "${_c}")
endforeach()
string(MD5 _abi_md5 "${_abi}")
string(SUBSTRING "${_abi_md5}" 0 8 EB_ABI_HEX)
add_compile_definitions(EB_ABI_HASH=0x${EB_ABI_HEX}u)
message(STATUS "engine/game interface: ${EB_ABI_HEX}")
file(WRITE ${CMAKE_BINARY_DIR}/eb_abi.txt "${EB_ABI_HEX}\n")

# Development only (Cemu tests of boss rematches): a boss to rematch next
# to the party. Never on in a release.
option(EB_REMATCH_TEST "development: a boss to rematch next to the party" OFF)
if(EB_REMATCH_TEST)
    add_compile_definitions(EB_REMATCH_TEST)
endif()

# Native game: translated code is generated locally from the user's ROM
# (tools/native) and passed in with -DEB_NATIVE_GEN=<dir>. Never committed.
set(EB_NATIVE_GEN "" CACHE PATH "Directory with generated native game code")
set(EB_RT_SOURCES native/runtime/snes_hw.c native/runtime/ppu_render.c native/runtime/widescreen.c native/runtime/view3d.c
                  native/runtime/spc.c native/runtime/dsp.c native/runtime/dsp_hw.c native/runtime/game_hooks.c
                  native/runtime/remote.c)
if(EB_NATIVE_GEN)
    file(GLOB EB_GEN_SOURCES ${EB_NATIVE_GEN}/*.c)
endif()
if(EB_NATIVE_GEN AND NOT EB_WIIU)
    add_library(ebgame STATIC ${EB_GEN_SOURCES} native/runtime/snes_hw.c native/runtime/ppu_render.c native/runtime/widescreen.c native/runtime/view3d.c native/runtime/spc.c native/runtime/dsp.c native/runtime/dsp_hw.c native/runtime/game_hooks.c native/runtime/remote.c)
    target_include_directories(ebgame PUBLIC native/runtime native/translator ${EB_NATIVE_GEN})
    # generated code is huge and goto-heavy: favour build time over warnings
    target_compile_options(ebgame PRIVATE -O2 -w)
    if(EB_TRACE)
        target_compile_definitions(ebgame PUBLIC EB_TRACE)
    endif()
endif()

add_library(ebcommon STATIC common/sha1.c common/rominfo.c common/randomizer.c common/ngplus.c common/levels.c
            common/udp.c common/netplay.c common/lobby.c common/eb_items.c common/rematch.c common/record.c common/upnp.c common/relay.c common/savefix.c common/emoji.c)
target_include_directories(ebcommon PUBLIC common)
# the release notes the Enhanced menu shows (Updates > View release notes)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/notes_data.c
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md -DOUT=${CMAKE_BINARY_DIR}/notes_data.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_notes.cmake
    DEPENDS CHANGELOG.md cmake/embed_notes.cmake)

if(WIN32)
    target_link_libraries(ebcommon PUBLIC ws2_32)
endif()

if(EB_WIIU)
    # ---- Wii U (devkitPro + wut toolchain + wiiu-sdl2) -------------------
    find_package(SDL2 REQUIRED)

    # The app is a small launcher plus two modules it loads at run time
    # (see wiiu/launcher/main.c):
    #   modules/engine.elf  everything except the game code (published)
    #   modules/game.elf    the game code, generated from the user's ROM
    #                       (-DEB_NATIVE_GEN=<dir>); never published
    set(EB_MODULE_FLAGS -O2 -msdata=none -G 0 -fno-common)
    set(EB_MODULE_DIR ${CMAKE_BINARY_DIR}/modules)
    file(MAKE_DIRECTORY ${EB_MODULE_DIR})

    function(eb_partial_link name objlib)
        set(out ${EB_MODULE_DIR}/${name}.elf)
        add_custom_command(OUTPUT ${out}
            COMMAND ${CMAKE_C_COMPILER} -nostdlib -r -o ${out} $<TARGET_OBJECTS:${objlib}> -lgcc
            COMMAND ${CMAKE_OBJCOPY} --strip-debug ${out}
            DEPENDS ${objlib} $<TARGET_OBJECTS:${objlib}>
            COMMAND_EXPAND_LISTS
            COMMENT "Linking module ${name}.elf")
        add_custom_target(${name}_module ALL DEPENDS ${out})
    endfunction()

    # HTTPS for the updater (wiiu-curl + mbedtls): the network thread and curl
    # live in the launcher (common/net.c); the engine calls eb_net_* through
    # the launcher's symbol table and never runs network code itself
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CURL REQUIRED libcurl)

    # the code map travels inside the engine (self-building engine)
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/codemap_data.c
        COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/data/codemap.bin -DOUT=${CMAKE_BINARY_DIR}/codemap_data.c
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_codemap.cmake
        DEPENDS data/codemap.bin cmake/embed_codemap.cmake)
    add_library(eb_engine_obj OBJECT ${EB_RT_SOURCES}
                frontend/main_native.c frontend/enhanced.c frontend/looks.c frontend/townmap.c frontend/log.c frontend/updater.c frontend/gpu_wiiu.c frontend/hwsnd_wiiu.c
                frontend/selfbuild.c frontend/selfupdate.c frontend/profiles.c frontend/saves.c frontend/online.c frontend/chatlayer.c frontend/inventory.c frontend/rematch.c frontend/playerprofile.c frontend/walk3d.c frontend/splash.c native/runtime/jit_rt.c native/runtime/jit_spc_rt.c native/runtime/jit_spc.c
                native/translator/recomp65.c native/translator/recomp_spc.c native/translator/optables.c
                native/translator/sbuf.c native/translator/mc.c native/translator/mc_ppc.c
                ${CMAKE_BINARY_DIR}/codemap_data.c ${CMAKE_BINARY_DIR}/notes_data.c
                common/sha1.c common/rominfo.c common/randomizer.c common/ngplus.c common/levels.c
                common/udp.c common/netplay.c common/lobby.c common/eb_items.c common/rematch.c common/record.c common/upnp.c common/relay.c common/savefix.c common/emoji.c)
    target_include_directories(eb_engine_obj PRIVATE frontend common native/runtime native/translator)
    target_compile_definitions(eb_engine_obj PRIVATE EB_ENGINE_MODULE EB_HAVE_NET EB_HAVE_LOBBY)
    target_compile_options(eb_engine_obj PRIVATE ${EB_MODULE_FLAGS} -Wall)
    if(TARGET SDL2::SDL2)
        target_link_libraries(eb_engine_obj PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(eb_engine_obj PRIVATE SDL2::SDL2-static)
    endif()
    eb_partial_link(engine eb_engine_obj)
    set(EB_HOST_GAME "")
    if(EB_NATIVE_GEN)
        add_library(eb_game_obj OBJECT ${EB_GEN_SOURCES})
        target_include_directories(eb_game_obj PRIVATE native/runtime ${EB_NATIVE_GEN})
        target_compile_options(eb_game_obj PRIVATE ${EB_MODULE_FLAGS} -w)
        eb_partial_link(game eb_game_obj)
        set(EB_HOST_GAME -DGAME=${EB_MODULE_DIR}/game.elf)
        set(EB_HOST_GAME_DEP ${EB_MODULE_DIR}/game.elf)
    endif()

    # launcher: system libraries + the symbol table the modules link against
    add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/host_syms.c
        COMMAND ${CMAKE_COMMAND} -DNM=${CMAKE_NM} -DENGINE=${EB_MODULE_DIR}/engine.elf ${EB_HOST_GAME}
                -DEXTRA=${CMAKE_CURRENT_SOURCE_DIR}/cmake/host_extra.txt -DOUT=${CMAKE_BINARY_DIR}/host_syms.c
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gen_host_syms.cmake
        DEPENDS ${EB_MODULE_DIR}/engine.elf ${EB_HOST_GAME_DEP} cmake/gen_host_syms.cmake cmake/host_extra.txt
        COMMENT "Generating launcher symbol table")
    set_source_files_properties(${CMAKE_BINARY_DIR}/host_syms.c PROPERTIES COMPILE_OPTIONS "-w;-fno-builtin")
    add_executable(earthbound-enhanced wiiu/launcher/main.c wiiu/launcher/modload.c wiiu/launcher/crash.c
                common/net.c ${CMAKE_BINARY_DIR}/host_syms.c)
    target_include_directories(earthbound-enhanced PRIVATE wiiu/launcher native/runtime common ${CURL_INCLUDE_DIRS})
    if(TARGET SDL2::SDL2main)
        target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2main)
    endif()
    if(TARGET SDL2::SDL2)
        target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2-static)
    endif()
    target_link_directories(earthbound-enhanced PRIVATE ${CURL_STATIC_LIBRARY_DIRS})
    # pkg-config's static list for wiiu-curl can miss the brotli decoder, so
    # name the compression libs explicitly after curl (order matters).
    target_link_libraries(earthbound-enhanced PRIVATE ${CURL_STATIC_LIBRARIES}
        brotlidec brotlicommon z m)
    target_compile_options(earthbound-enhanced PRIVATE -Wall -O2)
    # build the modules first: the launcher's symbol table is made from them
    # (without this, the module link rule can run twice in parallel builds)
    add_dependencies(earthbound-enhanced engine_module)
    if(TARGET game_module)
        add_dependencies(earthbound-enhanced game_module)
    endif()
    wut_create_rpx(earthbound-enhanced)
    wut_create_wuhb(earthbound-enhanced
        NAME "EarthBound Enhanced"
        SHORTNAME "EarthBound+"
        AUTHOR "solidport"
        ICON "${CMAKE_CURRENT_SOURCE_DIR}/wiiu/art/icon.png"
        TVSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/wiiu/art/tv.png"
        DRCSPLASH "${CMAKE_CURRENT_SOURCE_DIR}/wiiu/art/drc.png")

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
    add_executable(test_updater tests/test_updater.c frontend/selfupdate.c)
    target_include_directories(test_updater PRIVATE frontend common)
    target_link_libraries(test_updater PRIVATE ebcommon)
    add_test(NAME updater COMMAND test_updater)
    add_executable(test_profiles tests/test_profiles.c frontend/profiles.c)
    target_include_directories(test_profiles PRIVATE frontend common)
    target_link_libraries(test_profiles PRIVATE ebcommon)
    add_test(NAME profiles COMMAND test_profiles)
    add_executable(test_ngplus tests/test_ngplus.c)
    target_include_directories(test_ngplus PRIVATE common)
    target_link_libraries(test_ngplus PRIVATE ebcommon)
    add_test(NAME ngplus COMMAND test_ngplus)
    # online sessions over localhost (host, joiners, packet loss, LAN list)
    add_executable(test_netplay tests/test_netplay.c)
    target_link_libraries(test_netplay PRIVATE ebcommon)
    add_test(NAME netplay COMMAND test_netplay)
    add_executable(test_lobby tests/test_lobby.c)
    target_link_libraries(test_lobby PRIVATE ebcommon)
    add_test(NAME lobby COMMAND test_lobby)
    add_executable(test_items tests/test_items.c)
    target_link_libraries(test_items PRIVATE ebcommon)
    add_test(NAME items COMMAND test_items)
    add_executable(test_rematch tests/test_rematch.c)
    target_link_libraries(test_rematch PRIVATE ebcommon)
    add_test(NAME rematch COMMAND test_rematch)
    add_executable(test_record tests/test_record.c)
    target_link_libraries(test_record PRIVATE ebcommon)
    add_test(NAME record COMMAND test_record)
    add_executable(test_upnp tests/test_upnp.c)
    target_link_libraries(test_upnp PRIVATE ebcommon)
    add_test(NAME upnp COMMAND test_upnp)
    add_executable(test_savefix tests/test_savefix.c)
    target_link_libraries(test_savefix PRIVATE ebcommon)
    add_test(NAME savefix COMMAND test_savefix)
    add_executable(test_chatlayer tests/test_chatlayer.c frontend/chatlayer.c common/emoji.c)
    target_include_directories(test_chatlayer PRIVATE frontend)
    add_test(NAME chatlayer COMMAND test_chatlayer)
    add_executable(test_relay tests/test_relay.c)
    target_link_libraries(test_relay PRIVATE ebcommon)
    add_test(NAME relay COMMAND test_relay)
    add_executable(test_goods tests/test_goods.c frontend/inventory.c)
    target_include_directories(test_goods PRIVATE frontend native/runtime native/translator)
    target_link_libraries(test_goods PRIVATE ebcommon)
    add_test(NAME goods COMMAND test_goods WORKING_DIRECTORY ${CMAKE_BINARY_DIR})
    # walking in the 3D views: the left stick never turns the camera
    add_executable(test_walk3d tests/test_walk3d.c frontend/walk3d.c)
    target_include_directories(test_walk3d PRIVATE frontend)
    add_test(NAME walk3d COMMAND test_walk3d)
    add_executable(test_splash tests/test_splash.c frontend/splash.c)
    target_include_directories(test_splash PRIVATE frontend)
    add_test(NAME splash COMMAND test_splash)
    # the Enhanced Options' explanations fit their frames (with a ROM: EB_ROM)
    add_executable(test_menu tests/test_menu.c frontend/enhanced.c ${CMAKE_BINARY_DIR}/notes_data.c)
    target_include_directories(test_menu PRIVATE frontend common native/runtime)
    target_compile_definitions(test_menu PRIVATE EB_MENU_ALL EB_CHANGELOG="${CMAKE_CURRENT_SOURCE_DIR}/CHANGELOG.md")
    target_link_libraries(test_menu PRIVATE ebcommon)
    add_test(NAME menu COMMAND test_menu)
    # translator: the player's ROM + data/codemap.bin -> game code (C)
    set(EB_TRANSLATOR_SOURCES native/translator/recomp65.c native/translator/recomp_spc.c
                              native/translator/optables.c native/translator/sbuf.c)
    add_executable(ebtranslate native/translator/ebtranslate.c ${EB_TRANSLATOR_SOURCES})
    target_include_directories(ebtranslate PRIVATE native/translator)
    add_executable(test_translator tests/test_translator.c ${EB_TRANSLATOR_SOURCES})
    target_include_directories(test_translator PRIVATE native/translator)
    add_test(NAME translator COMMAND test_translator ${CMAKE_CURRENT_SOURCE_DIR}/data/codemap.bin)
    add_executable(test_log tests/test_log.c)
    target_include_directories(test_log PRIVATE frontend common)
    file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/logtest)
    add_test(NAME log COMMAND test_log WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/logtest)

    if(EB_NATIVE_GEN)
        add_executable(widetest native/test/widetest.c)
        target_link_libraries(widetest PRIVATE ebgame ebcommon m)
    endif()

    # ---- PC game (Windows / Linux, x86-64): the self-building engine ------
    # Finds your ROM in rom/ next to the program, makes the game code from it
    # at start-up (about a tenth of a second) and plays. Needs SDL2.
    find_package(SDL2 QUIET)
    if(SDL2_FOUND AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
        add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/codemap_data.c
            COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/data/codemap.bin -DOUT=${CMAKE_BINARY_DIR}/codemap_data.c
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_codemap.cmake
            DEPENDS data/codemap.bin cmake/embed_codemap.cmake)
        add_executable(earthbound-enhanced WIN32 ${EB_RT_SOURCES}
            frontend/main_native.c frontend/enhanced.c frontend/looks.c frontend/townmap.c frontend/log.c frontend/updater.c frontend/gpu_wiiu.c frontend/hwsnd_wiiu.c frontend/selfbuild.c frontend/selfupdate.c frontend/profiles.c frontend/saves.c frontend/online.c frontend/chatlayer.c frontend/inventory.c frontend/rematch.c frontend/playerprofile.c frontend/walk3d.c frontend/splash.c
            native/runtime/jit_rt.c native/runtime/jit_spc_rt.c native/runtime/jit_spc.c
            ${EB_TRANSLATOR_SOURCES} native/translator/mc.c native/translator/mc_x64.c
            ${CMAKE_BINARY_DIR}/codemap_data.c ${CMAKE_BINARY_DIR}/notes_data.c
            common/net_plain.c)
        # the online game list over plain HTTP (common/net_plain.c)
        target_compile_definitions(earthbound-enhanced PRIVATE EB_SELFBUILD EB_HAVE_LOBBY)
        target_include_directories(earthbound-enhanced PRIVATE frontend common native/runtime native/translator)
        if(TARGET SDL2::SDL2main)
            target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2main)
        endif()
        if(TARGET SDL2::SDL2)
            target_link_libraries(earthbound-enhanced PRIVATE SDL2::SDL2)
        else()
            target_include_directories(earthbound-enhanced PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(earthbound-enhanced PRIVATE ${SDL2_LIBRARIES})
        endif()
        target_link_libraries(earthbound-enhanced PRIVATE ebcommon)
        if(NOT WIN32)
            target_link_libraries(earthbound-enhanced PRIVATE m)
        else()
            target_link_options(earthbound-enhanced PRIVATE -static-libgcc)
        endif()
        # the PC game's plain-HTTP helper: requests and answers over 127.0.0.1
        add_executable(test_net_plain tests/test_net_plain.c common/net_plain.c)
        target_include_directories(test_net_plain PRIVATE common)
        if(TARGET SDL2::SDL2)
            target_link_libraries(test_net_plain PRIVATE SDL2::SDL2)
        else()
            target_include_directories(test_net_plain PRIVATE ${SDL2_INCLUDE_DIRS})
            target_link_libraries(test_net_plain PRIVATE ${SDL2_LIBRARIES})
        endif()
        if(WIN32)
            target_link_libraries(test_net_plain PRIVATE ws2_32)
        endif()
        add_test(NAME net_plain COMMAND test_net_plain)
        message(STATUS "PC game: yes (SDL2 ${SDL2_VERSION})")
    else()
        message(STATUS "PC game: no (needs SDL2 and an x86-64 PC)")
    endif()


endif()
