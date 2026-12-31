cmake_minimum_required(VERSION 3.16)
project(ClockworkDash LANGUAGES CXX)

# This engine distribution contains the library but omits its standalone
# demos, benchmark and test sources. Configure those optional targets here
# so a fresh build (or an older CMake cache) works without editing the engine.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/engine/examples/scene_demo.cpp"
   OR NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/engine/bench/net_bench.cpp")
    set(ENGINE_EXTRAS OFF CACHE BOOL "Build the engine's optional programs" FORCE)
endif()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/engine/tests")
    set(ENGINE_TESTS OFF CACHE BOOL "Build the engine's standalone tests" FORCE)
endif()

add_subdirectory(engine)
include(CTest)
add_subdirectory(game/clockwork_dash)
