cmake_minimum_required(VERSION 3.24)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" BOMB2K5_VERSION)
string(STRIP "${BOMB2K5_VERSION}" BOMB2K5_VERSION)
if(NOT BOMB2K5_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-.+)?$")
    message(FATAL_ERROR "Invalid VERSION: '${BOMB2K5_VERSION}'")
endif()
project(bomb2k5 VERSION "${CMAKE_MATCH_1}" LANGUAGES C CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BOMB2K5_BUILD_TESTS "Build the C++ tests" ON)

if(EMSCRIPTEN)
    add_compile_options(-pthread -fwasm-exceptions -msimd128)  # as in hell2k: every object must agree
endif()

if(NOT MSVC)
    # ARM64 has an instruction that multiplies and adds with one rounding. The PSP rounds twice, and so must we.
    add_compile_options(-ffp-contract=off)
endif()

# The PSP runtime (system calls, graphics, interpreter) is hell2k's, as a library. EXCLUDE_FROM_ALL:
# only what our targets link is compiled, not hell2k's own programs.
set(HELL2K_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/third_party/hell2k")
if(NOT EXISTS "${HELL2K_DIR}/src/third_party/PSPRecomp/.hell2k-patches")
    message(FATAL_ERROR "The PSP runtime is not ready. Build with build.py, which prepares it.")
endif()
set(HELL2K_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(HELL2K_ZERO_PRELOAD ON CACHE BOOL "" FORCE)
if(NOT EMSCRIPTEN)
    set(HELL2K_ENABLE_SDL3 ON CACHE BOOL "" FORCE)  # fetches SDL3 unless the system has it
endif()
add_subdirectory("${HELL2K_DIR}" "${CMAKE_BINARY_DIR}/hell2k" EXCLUDE_FROM_ALL)

# Our own targets build warning-free; vendored code is not held to this.
add_library(bomb2k5_warnings INTERFACE)  # hell2k's headers have warnings of their own
target_compile_options(bomb2k5_warnings INTERFACE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /utf-8>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>)

# Portable core: standard C++20 only, no SDL or OS headers.
add_library(bomb2k5_core STATIC src/core/version.cpp)
target_include_directories(bomb2k5_core PUBLIC src/core)
target_compile_definitions(bomb2k5_core PRIVATE BOMB2K5_VERSION="${BOMB2K5_VERSION}")
target_link_libraries(bomb2k5_core PRIVATE bomb2k5_warnings)

# Translates the game's code to WebAssembly or ARM64 while it runs. Elsewhere it only says that it is not available.
add_library(bomb2k5_jit STATIC src/jit/arm64_compiler.cpp src/jit/region_jit.cpp src/jit/region_translator.cpp)
target_include_directories(bomb2k5_jit PUBLIC src/jit)
target_link_libraries(bomb2k5_jit PUBLIC psprecomp_core PRIVATE bomb2k5_warnings)

# The game's own side of the runtime, shared by every program below.
add_library(bomb2k5_game STATIC src/game/board_touch.cpp src/game/bomb_seed.cpp src/game/cheats.cpp src/game/debug_mode.cpp src/game/direct_touch.cpp src/game/frame_rate.cpp src/game/game_state.cpp src/game/menu_touch.cpp src/game/options_menu.cpp src/game/piece_choice.cpp src/game/player_name.cpp src/game/quick_loading.cpp src/game/save_summary.cpp src/game/session.cpp src/game/smart_bomb.cpp)
target_include_directories(bomb2k5_game PUBLIC src/game)
target_link_libraries(bomb2k5_game PUBLIC hell2k_host bomb2k5_jit PRIVATE bomb2k5_warnings)

# Where two devices meet to exchange a save: one address for the page, Android and Windows.
set(PORTAL_FILE "${CMAKE_CURRENT_SOURCE_DIR}/config/web-portal.json")
file(READ "${PORTAL_FILE}" PORTAL)
string(JSON BOMB2K5_RELAY_URL GET "${PORTAL}" relayUrl)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PORTAL_FILE}")
if(WIN32)
    add_library(bomb2k5_sync STATIC "${HELL2K_DIR}/src/platform/memory_card_sync.cpp")  # vendored: not held to our warnings
    target_include_directories(bomb2k5_sync PUBLIC "${HELL2K_DIR}/src/platform")
    target_link_libraries(bomb2k5_sync PUBLIC winhttp bcrypt)
endif()

if(NOT EMSCRIPTEN)
    set(APP_SOURCES src/app/main.cpp src/app/audio.cpp src/app/name_keyboard.cpp src/app/overlay.cpp src/app/player_files.cpp
        src/app/screen.cpp src/app/settings.cpp src/app/sync_screen.cpp src/app/system_movie_decoder.cpp)
    if(ANDROID)  # built by android/: GameActivity loads libmain.so
        add_library(bomb2k5 SHARED ${APP_SOURCES} src/app/android.cpp src/app/android_movie_decoder.cpp)
        target_link_libraries(bomb2k5 PRIVATE mediandk)
        set_target_properties(bomb2k5 PROPERTIES OUTPUT_NAME main)
        set_target_properties(hell2k_sdl3 PROPERTIES OUTPUT_NAME hell2k_unused)  # never built, but it would have the same name
    else()
        add_executable(bomb2k5 WIN32 ${APP_SOURCES})
    endif()
    target_include_directories(bomb2k5 PRIVATE "${HELL2K_DIR}/src/platform")
    target_link_libraries(bomb2k5 PRIVATE bomb2k5_core bomb2k5_game SDL3::SDL3 bomb2k5_warnings)
    target_compile_definitions(bomb2k5 PRIVATE BOMB2K5_RELAY_URL="${BOMB2K5_RELAY_URL}")
    if(MINGW)
        target_link_options(bomb2k5 PRIVATE -static)  # no libstdc++/libgcc DLLs to ship
    endif()
    if(WIN32)
        target_sources(bomb2k5 PRIVATE packaging/windows/bomb2k5.rc src/app/sync_link.cpp)
        target_link_libraries(bomb2k5 PRIVATE bomb2k5_sync mfuuid ole32)
        add_custom_command(TARGET bomb2k5 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:bomb2k5>")
    endif()
endif()

# Development tool, not installed: the game without a window, reading files extracted into work/.
add_executable(bomb2k5_headless src/headless/main.cpp)
target_include_directories(bomb2k5_headless PRIVATE tests)  # unicorn_machine.hpp
target_link_libraries(bomb2k5_headless PRIVATE bomb2k5_core bomb2k5_game ${CMAKE_DL_LIBS} bomb2k5_warnings)
if(MINGW)
    target_link_options(bomb2k5_headless PRIVATE -static)
endif()
if(EMSCRIPTEN)
    # Runs in Node, to measure WebAssembly on the same scenes without a browser.
    target_compile_options(bomb2k5_headless PRIVATE -O3)
    target_link_options(bomb2k5_headless PRIVATE
        "--pre-js=${CMAKE_CURRENT_SOURCE_DIR}/src/headless/node_window.js"
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=node,worker -sNODERAWFS=1 -sEXIT_RUNTIME=1
        -sINITIAL_MEMORY=268435456 -sSTACK_SIZE=8388608 -sPTHREAD_POOL_SIZE=2
        -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=wasmMemory,wasmTable
        -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2)
endif()

if(EMSCRIPTEN)
    add_executable(bomb2k5_jit_tests tests/test_region_jit.cpp)
    target_link_libraries(bomb2k5_jit_tests PRIVATE bomb2k5_jit bomb2k5_warnings)
    target_link_options(bomb2k5_jit_tests PRIVATE
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=node,worker -sEXIT_RUNTIME=1 -sINITIAL_MEMORY=268435456
        -sSTACK_SIZE=8388608 -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=wasmMemory,wasmTable)

    # The program of the web page. build.py puts it beside web/ to make the site.
    add_executable(bomb2k5_web src/web/main.cpp)
    set_target_properties(bomb2k5_web PROPERTIES OUTPUT_NAME bomb2k5)
    target_link_libraries(bomb2k5_web PRIVATE bomb2k5_core bomb2k5_game bomb2k5_warnings)
    target_compile_options(bomb2k5_web PRIVATE -O3)
    target_link_options(bomb2k5_web PRIVATE
        -O2 -pthread -fwasm-exceptions -sENVIRONMENT=web,worker -sEXIT_RUNTIME=0 -sFORCE_FILESYSTEM=1 -lidbfs.js
        -sINITIAL_MEMORY=335544320 -sSTACK_SIZE=8388608 -sPTHREAD_POOL_SIZE=1 -sDEFAULT_PTHREAD_STACK_SIZE=2097152
        -sOFFSCREENCANVAS_SUPPORT=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
        "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
        -sALLOW_TABLE_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=UTF8ToString,wasmMemory,wasmTable)
endif()

if(NOT EMSCRIPTEN AND NOT ANDROID)
    install(TARGETS bomb2k5 RUNTIME DESTINATION .)
    if(WIN32)
        install(FILES "$<TARGET_FILE:SDL3::SDL3>" DESTINATION .)
    endif()
    install(FILES "${HELL2K_DIR}/THIRD_PARTY_LICENSES.md" DESTINATION . RENAME THIRD_PARTY_LICENSES-hell2k.md)
endif()
install(FILES THIRD_PARTY_LICENSES.md README.md DESTINATION .)
install(FILES LICENSE DESTINATION . OPTIONAL)  # build.py makes no package without it

if(BOMB2K5_BUILD_TESTS)
    enable_testing()
    add_executable(bomb2k5_tests tests/test_core.cpp)
    target_link_libraries(bomb2k5_tests PRIVATE bomb2k5_core bomb2k5_warnings)
    add_test(NAME core COMMAND bomb2k5_tests)
    add_executable(bomb2k5_game_tests tests/test_smart_bomb.cpp)
    target_link_libraries(bomb2k5_game_tests PRIVATE bomb2k5_game bomb2k5_warnings)
    if(MINGW)
        target_link_options(bomb2k5_game_tests PRIVATE -static)
    endif()
    add_test(NAME smart_bomb COMMAND bomb2k5_game_tests)
    if(NOT EMSCRIPTEN)
        add_executable(bomb2k5_settings_tests tests/test_settings.cpp src/app/name_keyboard.cpp src/app/overlay.cpp src/app/settings.cpp src/app/sync_screen.cpp)
        target_include_directories(bomb2k5_settings_tests PRIVATE src/app "${HELL2K_DIR}/src/platform")
        target_link_libraries(bomb2k5_settings_tests PRIVATE bomb2k5_game SDL3::SDL3 bomb2k5_warnings)
        if(MINGW)
            target_link_options(bomb2k5_settings_tests PRIVATE -static)
        endif()
        add_test(NAME settings COMMAND bomb2k5_settings_tests)
        add_executable(bomb2k5_sync_tests tests/test_sync.cpp src/app/name_keyboard.cpp src/app/overlay.cpp src/app/settings.cpp src/app/sync_screen.cpp)
        target_include_directories(bomb2k5_sync_tests PRIVATE src/app "${HELL2K_DIR}/src/platform")
        target_link_libraries(bomb2k5_sync_tests PRIVATE bomb2k5_game SDL3::SDL3 bomb2k5_warnings)
        if(WIN32)
            target_sources(bomb2k5_sync_tests PRIVATE src/app/sync_link.cpp)
            target_link_libraries(bomb2k5_sync_tests PRIVATE bomb2k5_sync)
        endif()
        if(MINGW)
            target_link_options(bomb2k5_sync_tests PRIVATE -static)
        endif()
        add_test(NAME sync COMMAND bomb2k5_sync_tests)
        add_executable(bomb2k5_jit_tests tests/test_region_jit.cpp)
        target_link_libraries(bomb2k5_jit_tests PRIVATE bomb2k5_jit ${CMAKE_DL_LIBS} bomb2k5_warnings)
        if(MINGW)
            target_link_options(bomb2k5_jit_tests PRIVATE -static)
        endif()
        add_test(NAME jit COMMAND bomb2k5_jit_tests)
        set_tests_properties(jit PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
