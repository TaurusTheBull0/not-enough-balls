# Not Enough Balls: the game, its test harnesses and the paper's figure generator.
#
#   cmake -B build                               configure: an installed raylib is used, else one is downloaded and built
#   cmake --build build --parallel               the game -> ./NotEnoughBalls (repo root); the harnesses -> build/
#   ctest --test-dir build                       every harness (Visual Studio and Xcode: add -C Release)
#   cmake --build build --target screenshots     the ui_smoke screenshot set -> build/screenshots (needs a display)
cmake_minimum_required(VERSION 3.24)
project(NotEnoughBalls LANGUAGES CXX)

# The harnesses replay every recorded round several times over, so an unoptimized build is slow.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release, RelWithDebInfo or MinSizeRel" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- raylib: the installed package if there is one (5.5 or newer), else the pinned release, built static ----
include(FetchContent)
FetchContent_Declare(raylib
    URL      https://github.com/raysan5/raylib/archive/refs/tags/6.2.tar.gz
    URL_HASH SHA256=df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee
    FIND_PACKAGE_ARGS 5.5)
FetchContent_MakeAvailable(raylib)
if(raylib_FOUND)
    message(STATUS "raylib: using the installed ${raylib_VERSION}")
else()
    message(STATUS "raylib: building 6.2 from source")
endif()

# ---- flags shared by every target of this project (kept off raylib's own sources) ----
add_library(neb_options INTERFACE)
if(MSVC)
    target_compile_options(neb_options INTERFACE /W4 /permissive- /utf-8)
    target_compile_definitions(neb_options INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
    # -ffp-contract=off: no fused multiply-adds, so a trajectory is the same arithmetic on every CPU.
    target_compile_options(neb_options INTERFACE -Wall -Wextra -ffp-contract=off)
endif()

# ---- the modules that must compile without raylib ----
# tests/no_raylib/raylib.h is an #error and comes first on the include path, so including raylib from
# any of these fails the build.
add_library(neb_core STATIC
    src/app.cpp
    src/export_log.cpp
    src/game.cpp
    src/game_log.cpp
    src/gameplay.cpp
    src/physics.cpp
    src/settings.cpp
    src/theme.cpp
    src/title_mark.cpp)
target_include_directories(neb_core PUBLIC src)
target_include_directories(neb_core BEFORE PRIVATE tests/no_raylib)
target_link_libraries(neb_core PUBLIC neb_options)

# ---- the raylib side: board drawing, sound and every screen (shared by the game and ui_smoke) ----
add_library(neb_ui OBJECT
    src/renderer.cpp
    src/sound.cpp
    src/ui_debug.cpp
    src/ui_editor.cpp
    src/ui_history.cpp
    src/ui_hub.cpp
    src/ui_menu.cpp
    src/ui_overlays.cpp
    src/ui_settings.cpp
    src/ui_widgets.cpp)
target_link_libraries(neb_ui PUBLIC neb_core raylib)

# ---- the game ----
# It lands in the repo root because assets/, data/ and exports/ are reached by relative paths.
add_executable(NotEnoughBalls src/main.cpp)
target_link_libraries(NotEnoughBalls PRIVATE neb_ui)
set_target_properties(NotEnoughBalls PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/$<0:>"   # the empty expression stops a per-config subfolder
    WIN32_EXECUTABLE ON)                                   # Windows: a window, no console behind it
if(MSVC)
    target_link_options(NotEnoughBalls PRIVATE /ENTRY:mainCRTStartup)   # keep main() under the GUI subsystem
endif()

# ---- harnesses (raylib-free unless noted); run from the repo root, where the fixtures and assets are ----
enable_testing()
file(GLOB NEB_FIXTURES CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" tests/fixtures/*.json)

function(neb_harness name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE neb_core)
endfunction()
function(neb_test name)
    add_test(NAME ${name} COMMAND ${ARGN} WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endfunction()

neb_harness(physics_audit tests/physics_audit.cpp)
neb_test(physics_unit     physics_audit --unit)
neb_test(physics_fixtures physics_audit --audit ${NEB_FIXTURES})

neb_harness(volley_stats tests/volley_stats.cpp)
neb_test(volley_stats volley_stats --every 0 tests/fixtures/not_enough_balls_game_3.json)

# The oracle builds its own copy of the engine with NEB_SIM_CHECKS, which asserts on every re-point.
add_executable(sim_oracle tests/sim_oracle.cpp src/physics.cpp src/game.cpp src/game_log.cpp)
target_include_directories(sim_oracle PRIVATE src)
target_compile_definitions(sim_oracle PRIVATE NEB_SIM_CHECKS)
target_link_libraries(sim_oracle PRIVATE neb_options)
neb_test(oracle_frame_step  sim_oracle --tol 0 --dt 0.025 --max-report 3 ${NEB_FIXTURES})   # 25 ms of volley time per update
neb_test(oracle_wide_step   sim_oracle --tol 0 --dt 50 --max-report 3 ${NEB_FIXTURES})      # several board crossings
neb_test(oracle_sprint      sim_oracle --tol 0 --engine sprint --max-report 3 ${NEB_FIXTURES})             # one call per volley
neb_test(oracle_sprint_cuts sim_oracle --tol 0 --engine sprint --budget 97 --max-report 3 ${NEB_FIXTURES}) # cut and resume

neb_harness(theme_audit tests/theme_audit.cpp)
neb_test(theme_audit theme_audit)

neb_harness(title_audit tests/title_audit.cpp)
neb_test(title_audit title_audit)

# The paper's figure generator: built so it keeps compiling against the engine; run by hand (build/figdata).
neb_harness(figdata docs/paper/figdata.cpp)

# The screenshot harness needs raylib and a display, so it is a target to run on request, not a test.
add_executable(ui_smoke tests/ui_smoke.cpp)
target_link_libraries(ui_smoke PRIVATE neb_ui)
add_custom_target(screenshots
    COMMAND ui_smoke "${CMAKE_BINARY_DIR}/screenshots"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "ui_smoke: writing the screenshot set to ${CMAKE_BINARY_DIR}/screenshots"
    VERBATIM USES_TERMINAL)
