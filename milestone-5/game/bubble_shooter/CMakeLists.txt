# Bubble Shooter - a standalone game project on the Team 16 engine.
#
# From the milestone-5 folder, the one that holds engine/ and game/:
#     cmake -S game/bubble_shooter -B build/bubble_shooter
#     cmake --build build/bubble_shooter
#     ./build/bubble_shooter/bin/bubble_shooter
#     ctest --test-dir build/bubble_shooter --output-on-failure
#
# The engine (../../engine) is imported read-only with add_subdirectory();
# nothing in the engine's own CMakeLists.txt is edited. Its options are set
# from here.
cmake_minimum_required(VERSION 3.16)
project(BubbleShooter CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# --- the engine, untouched ----------------------------------------------------
get_filename_component(ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../engine" ABSOLUTE)
if(NOT EXISTS "${ENGINE_ROOT}/include/engine/Engine.hpp")
    message(FATAL_ERROR "Engine not found at ${ENGINE_ROOT}")
endif()

# The engine's own options. Its CMakeLists requires CMake 3.16, so option()
# honours these normal variables (policy CMP0077). Its example, benchmark
# and tests are not part of this game.
set(ENGINE_EXTRAS OFF)
set(ENGINE_TESTS OFF)

# A source directory outside this tree needs its own binary directory.
# SYSTEM (CMake 3.25+) makes the game's stricter warning flags skip the
# engine's headers, which this project must not edit.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.25)
    add_subdirectory("${ENGINE_ROOT}" "${CMAKE_BINARY_DIR}/engine" SYSTEM)
else()
    add_subdirectory("${ENGINE_ROOT}" "${CMAKE_BINARY_DIR}/engine")
endif()

set(BUBBLE_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)

# --- game logic: everything the tests exercise, no window needed -------------
add_library(bubble_logic STATIC
    src/HexGrid.cpp
    src/Board.cpp
    src/ShotPhysics.cpp
    src/BubbleGame.cpp
)
target_include_directories(bubble_logic PUBLIC src)
target_link_libraries(bubble_logic PUBLIC engine)
target_compile_options(bubble_logic PRIVATE ${BUBBLE_WARNINGS})

# --- presentation: procedural textures, HUD, overlays -------------------------
add_library(bubble_view STATIC
    src/BubbleTextures.cpp
    src/BubbleRenderer.cpp
    src/CardText.cpp
    src/DemoScript.cpp
)
target_link_libraries(bubble_view PUBLIC bubble_logic)
target_compile_options(bubble_view PRIVATE ${BUBBLE_WARNINGS})

# --- the game -------------------------------------------------------------------
# bin/ sits one level below the build folder, so the engine's
# kit::SaveShot ("<exe dir>/../screenshots") writes into
# build/bubble_shooter/screenshots/ whatever directory the game is launched
# from. The game loads no files at run time: every texture is generated.
add_executable(bubble_shooter src/main.cpp)
target_link_libraries(bubble_shooter PRIVATE bubble_view)
target_compile_options(bubble_shooter PRIVATE ${BUBBLE_WARNINGS})
set_target_properties(bubble_shooter PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# --- the game's own tests ---------------------------------------------------------
enable_testing()
foreach(TEST bubble_logic_test bubble_game_test)
    add_executable(${TEST} tests/${TEST}.cpp)
    target_link_libraries(${TEST} PRIVATE bubble_logic)
    target_compile_options(${TEST} PRIVATE ${BUBBLE_WARNINGS})
    set_target_properties(${TEST} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    add_test(NAME ${TEST} COMMAND ${TEST})
endforeach()
