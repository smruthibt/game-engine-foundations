
cmake_minimum_required(VERSION 3.16)
project(Team16Engine CXX)

find_package(SDL3 REQUIRED)
find_package(SDL3_image REQUIRED)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ZMQ REQUIRED IMPORTED_TARGET libzmq)
find_path(CPPZMQ_INCLUDE_DIR zmq.hpp)
if(NOT CPPZMQ_INCLUDE_DIR)
    message(FATAL_ERROR "cppzmq (zmq.hpp) not found - brew install cppzmq")
endif()

add_library(engine STATIC
    src/Engine.cpp
    src/Entity.cpp
    src/Physics.cpp
    src/Input.cpp
    src/Collision.cpp
    src/Scaling.cpp
    src/Timeline.cpp
    src/Network.cpp
    src/JobSystem.cpp
    src/Server.cpp
    src/Client.cpp
    src/Peer.cpp
    src/World.cpp
    src/Serialize.cpp
    src/Components.cpp
    src/Systems.cpp
    src/Snapshot.cpp
    src/NetScene.cpp
)
target_compile_features(engine PUBLIC cxx_std_17)
target_include_directories(engine PUBLIC include)


target_include_directories(engine PRIVATE ${CPPZMQ_INCLUDE_DIR})
target_link_libraries(engine PUBLIC SDL3::SDL3 SDL3_image::SDL3_image PkgConfig::ZMQ)


option(ENGINE_EXTRAS "Build scene_demo and net_bench" ON)
if(ENGINE_EXTRAS)
    add_executable(scene_demo examples/scene_demo.cpp)
    add_executable(net_bench bench/net_bench.cpp)
    foreach(EXTRA scene_demo net_bench)
        target_link_libraries(${EXTRA} PRIVATE engine)
        set_target_properties(${EXTRA} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    endforeach()
endif()

option(ENGINE_TESTS "Build the engine's tests (engine/tests/)" OFF)
if(ENGINE_TESTS)
    foreach(TEST timeline_test integration_test net_test jobsystem_test collision_test
                 engine_server_test engine_client_test engine_peer_test frametime_test iteration_test
                 object_model_test systems_test snapshot_test netscene_test)
        add_executable(${TEST} tests/${TEST}.cpp)
        target_link_libraries(${TEST} PRIVATE engine)
        set_target_properties(${TEST} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
    endforeach()
endif()
