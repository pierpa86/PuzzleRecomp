# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of cps2recomp.
#
# The SPF2T launcher fork: the shared launcher (recomp-common/launcher, copied into launcher/) with its setup
# wizard added (launcher/src/wizard.cpp): ROM, CRC32 control, build the game, then the launcher's own first page
# opens with all the options. Builds against the toolkit beside this folder (../cps2recomp, ../.tools): build.ps1.
cmake_minimum_required(VERSION 3.20)
project(spf2t_launcher_fork CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(FORK_HERE "${CMAKE_CURRENT_LIST_DIR}")
if(EXISTS "${FORK_HERE}/deps/cps2recomp")
    set(FORK_PROJECT "${FORK_HERE}/deps/cps2recomp")
else()
    set(FORK_PROJECT "${FORK_HERE}/../cps2recomp")
endif()
set(FORK_RECOMP "${FORK_PROJECT}/recomp-common")
set(FORK_LAUNCHER "${FORK_HERE}/launcher")

set(GAME_NAME "Super Puzzle Fighter II Turbo")
set(GAME_EXE "puzzle_fighter")
set(APP_ID "io.github.tmcleroy.puzzlefighter")
set(HOME_ENV "PUZZLE_FIGHTER_HOME")
set(DISCLAIMER "Not affiliated with Capcom.")
set(ROM_SET "spf2t")
set(ROM_PARENT "")
set(ROM_NAME "Super Puzzle Fighter II Turbo (Europe 960529)")
set(ROM_PROGRAM "pzfe.03:2af51954 pzf.04:b80649e2")
set(ROM_GRAPHICS "@800000 pzf.14m:2d4881cb pzf.16m:4b0fd1be pzf.18m:e43aac33 pzf.20m:7f536ff1")
set(ROM_SOUND_PROGRAM "pzf.01:600fb2a3 pzf.02:496076e0")
set(ROM_SAMPLES "pzf.11m:78442743 pzf.12m:399d2c7b")
set(ROM_KEY "spf2t.key:4c4dc7e3")
set(OTHER_SET "spf2ta | Super Puzzle Fighter II Turbo (Asia 960529) | pzfa.03:3cecfa78 pzf.04:b80649e2 | spf2ta.key:61e93a18")
set(GAMES_VERSION "2.7.0")

find_package(SDL3 CONFIG REQUIRED)
set(ZLIB_USE_STATIC_LIBS ON)
find_package(ZLIB REQUIRED)
include(FetchContent)
set(RECOMP_ARCHIVE_RAR ON)
include(${FORK_RECOMP}/archive.cmake)

FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.9b.tar.gz
        https://codeload.github.com/ocornut/imgui/tar.gz/refs/tags/v1.92.9b
        https://github.com/ocornut/imgui/archive/refs/tags/v1.92.9b.tar.gz
    URL_HASH SHA256=21d8a0a565e85dce943e375db00812c2f3f0ab21f3f0f7964e364a63422d7f99
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(inter
    URL https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
        https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
    URL_HASH SHA256=9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_Declare(stb
    URL https://github.com/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz
        https://codeload.github.com/nothings/stb/tar.gz/21866938dc8288aec83f31bb02e655a0d3847cd7
    URL_HASH SHA256=53acae7521c3456309e5ca44a738819040e2c458b1a8e808d2950abbea5e146c
    DOWNLOAD_EXTRACT_TIMESTAMP ON)
FetchContent_MakeAvailable(imgui inter stb)

add_library(fork_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(fork_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(fork_imgui PUBLIC IMGUI_DEFINE_MATH_OPERATORS IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)
target_link_libraries(fork_imgui PUBLIC SDL3::SDL3)

set(FORK_FONTS "${CMAKE_CURRENT_BINARY_DIR}/fonts.cpp")
add_custom_command(OUTPUT "${FORK_FONTS}"
    COMMAND "${CMAKE_COMMAND}" -DOUT=${FORK_FONTS}
            -DREGULAR=${inter_SOURCE_DIR}/extras/ttf/Inter-Regular.ttf
            -DSEMIBOLD=${inter_SOURCE_DIR}/extras/ttf/Inter-SemiBold.ttf
            -DFLAGS=${FORK_LAUNCHER}/flags.png
            -P "${FORK_LAUNCHER}/embed_fonts.cmake"
    DEPENDS "${FORK_LAUNCHER}/embed_fonts.cmake" "${FORK_LAUNCHER}/flags.png"
    VERBATIM)

set(RECOMP_LAUNCHER "${FORK_RECOMP}/launcher")
add_executable(launcher_fork
    ${FORK_LAUNCHER}/src/main.cpp ${FORK_LAUNCHER}/src/wizard.cpp ${FORK_LAUNCHER}/src/app.cpp
    ${RECOMP_LAUNCHER}/src/big_picture.cpp ${RECOMP_LAUNCHER}/src/preview.cpp
    ${RECOMP_LAUNCHER}/src/clips.cpp ${RECOMP_LAUNCHER}/src/game_process.cpp ${RECOMP_LAUNCHER}/src/chime.cpp
    ${RECOMP_LAUNCHER}/src/startup.cpp ${RECOMP_LAUNCHER}/src/steam.cpp ${RECOMP_LAUNCHER}/src/online.cpp
    ${RECOMP_LAUNCHER}/src/covers.cpp ${RECOMP_LAUNCHER}/src/jpeg_to_png.cpp ${RECOMP_LAUNCHER}/src/flags.cpp
    ${RECOMP_LAUNCHER}/src/run_program.cpp ${RECOMP_LAUNCHER}/src/ui.cpp
    ${FORK_RECOMP}/settings.cpp
    ${FORK_PROJECT}/launcher/src/description.cpp ${FORK_PROJECT}/launcher/src/romcheck.cpp
    ${FORK_PROJECT}/machine/romset.cpp ${FORK_PROJECT}/machine/cps2crypt.cpp ${FORK_PROJECT}/machine/kabuki.cpp
    "${FORK_FONTS}")
set_target_properties(launcher_fork PROPERTIES OUTPUT_NAME "spf2t-launcher-fork")
target_include_directories(launcher_fork PRIVATE ${FORK_LAUNCHER}/src ${RECOMP_LAUNCHER}/src ${FORK_RECOMP} ${FORK_PROJECT} ${FORK_PROJECT}/machine ${stb_SOURCE_DIR})
target_compile_definitions(launcher_fork PRIVATE
    LAUNCHER_GAME_NAME="${GAME_NAME}" LAUNCHER_GAME_EXE="${GAME_EXE}" LAUNCHER_APP_ID="${APP_ID}"
    LAUNCHER_HOME_ENV="${HOME_ENV}" LAUNCHER_DISCLAIMER="${DISCLAIMER}" GAMES_VERSION="${GAMES_VERSION}"
    FORK_HOME_ENV="${HOME_ENV}"
    LAUNCHER_ROM_SET="${ROM_SET}" LAUNCHER_ROM_PARENT="${ROM_PARENT}" LAUNCHER_ROM_NAME="${ROM_NAME}"
    LAUNCHER_ROM_PROGRAM="${ROM_PROGRAM}" LAUNCHER_ROM_GRAPHICS="${ROM_GRAPHICS}"
    LAUNCHER_ROM_SOUND_PROGRAM="${ROM_SOUND_PROGRAM}" LAUNCHER_ROM_SAMPLES="${ROM_SAMPLES}" LAUNCHER_ROM_KEY="${ROM_KEY}"
    LAUNCHER_DISPLAY_SWITCHES="" LAUNCHER_PLAYERS="" LAUNCHER_BUTTONS="" LAUNCHER_BOARD="" LAUNCHER_CPS_B=""
    LAUNCHER_OTHER_SET="${OTHER_SET}" LAUNCHER_EXTRA_SET="")
target_link_libraries(launcher_fork PRIVATE fork_imgui SDL3::SDL3 ZLIB::ZLIB recomp_archive)
if(WIN32 AND FORK_EMBEDDED_GAME AND EXISTS "${FORK_EMBEDDED_GAME}")
    enable_language(RC)
    file(TO_CMAKE_PATH "${FORK_EMBEDDED_GAME}" FORK_GAME_RC_FILE)
    set(FORK_GAME_RC "${CMAKE_CURRENT_BINARY_DIR}/embedded_game.rc")
    file(WRITE "${FORK_GAME_RC}" "101 RCDATA \"${FORK_GAME_RC_FILE}\"\n")
    target_sources(launcher_fork PRIVATE "${FORK_GAME_RC}")
    target_compile_definitions(launcher_fork PRIVATE FORK_EMBEDDED_GAME=1)
endif()
if(WIN32)
    target_link_libraries(launcher_fork PRIVATE iphlpapi ws2_32 winhttp)
    target_compile_definitions(launcher_fork PRIVATE RECOMP_WINHTTP=1)
    set_target_properties(launcher_fork PROPERTIES WIN32_EXECUTABLE ON)
endif()
