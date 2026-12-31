# INVADERS - the CSC 581 Space Invaders assignment (Milestone 5), a
# standalone project on the Team 16 engine.
#
# From the submission folder, the one that holds engine/ and game/:
#     cmake -S game/space_invaders -B build/space_invaders
#     cmake --build build/space_invaders
#     ctest --test-dir build/space_invaders --output-on-failure
#     ./build/space_invaders/bin/space_invaders
#
# The engine (../../engine) is imported read-only with add_subdirectory() into
# its own binary directory; nothing in the engine (or in any other game) is
# edited, and this project neither includes nor links anything of Bubble
# Shooter's.
cmake_minimum_required(VERSION 3.16)
project(SpaceInvaders CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# --- the engine, untouched ------------------------------------------------------
get_filename_component(ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../engine" ABSOLUTE)
if(NOT EXISTS "${ENGINE_ROOT}/include/engine/Engine.hpp")
    message(FATAL_ERROR "Engine not found at ${ENGINE_ROOT}")
endif()

# The engine's own options, set from here (its CMakeLists requires 3.16, so
# option() honours these normal variables - policy CMP0077). Its example,
# benchmark and tests are not part of this game.
set(ENGINE_EXTRAS OFF)
set(ENGINE_TESTS OFF)

# A source directory outside this tree needs its own binary directory. SYSTEM
# (CMake 3.25+) keeps this project's warning flags off the engine's headers.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.25)
    add_subdirectory("${ENGINE_ROOT}" "${CMAKE_BINARY_DIR}/engine" SYSTEM)
else()
    add_subdirectory("${ENGINE_ROOT}" "${CMAKE_BINARY_DIR}/engine")
endif()

set(SI_WARNINGS -Wall -Wextra -Wpedantic -Wshadow)

# --- game logic: everything the tests drive, no window ----------------------------
add_library(si_logic STATIC
    src/Config.cpp
    src/SpawnBudget.cpp
    src/Sweep.cpp
    src/Formation.cpp
    src/Upgrades.cpp
    src/Boss.cpp
    src/Game.cpp
)
target_include_directories(si_logic PUBLIC src)
target_link_libraries(si_logic PUBLIC engine)
target_compile_options(si_logic PRIVATE ${SI_WARNINGS})

# --- presentation: procedural sprites, HUD and overlays, the demo autopilot ---------
add_library(si_view STATIC
    src/BodyFont.cpp
    src/Sprites.cpp
    src/View.cpp
    src/Autopilot.cpp
)
target_link_libraries(si_view PUBLIC si_logic)
target_compile_options(si_view PRIVATE ${SI_WARNINGS})

# --- the game ---------------------------------------------------------------------------
# bin/ is one level below the build folder, so the engine's kit::SaveShot
# ("<executable dir>/../screenshots") writes to build/space_invaders/screenshots/
# from whatever directory the game is launched. The game loads no files at
# run time - every sprite is generated in code - so the launch directory
# never matters.
add_executable(space_invaders src/main.cpp)
target_link_libraries(space_invaders PRIVATE si_view)
target_compile_options(space_invaders PRIVATE ${SI_WARNINGS})
set_target_properties(space_invaders PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# --- the game's own tests (headless: no window, no SDL video) ----------------------------
enable_testing()
set(SI_TESTS
    si_formation_test
    si_sweep_test
    si_upgrades_test
    si_boss_test
    si_input_test
    si_flow_test
    si_memory_test
)
foreach(TEST ${SI_TESTS})
    add_executable(${TEST} tests/${TEST}.cpp)
    target_link_libraries(${TEST} PRIVATE si_logic)
    target_include_directories(${TEST} PRIVATE tests)
    target_compile_options(${TEST} PRIVATE ${SI_WARNINGS})
    set_target_properties(${TEST} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ${TEST} COMMAND ${TEST})
    set_tests_properties(${TEST} PROPERTIES LABELS "game" TIMEOUT 60)
endforeach()
# The rules card's body font lives with the presentation code (si_view); its
# test only measures glyphs, so it still needs no window.
add_executable(si_bodyfont_test tests/si_bodyfont_test.cpp)
target_link_libraries(si_bodyfont_test PRIVATE si_view)
target_include_directories(si_bodyfont_test PRIVATE tests)
target_compile_options(si_bodyfont_test PRIVATE ${SI_WARNINGS})
set_target_properties(si_bodyfont_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME si_bodyfont_test COMMAND si_bodyfont_test)
set_tests_properties(si_bodyfont_test PROPERTIES LABELS "game" TIMEOUT 60)
