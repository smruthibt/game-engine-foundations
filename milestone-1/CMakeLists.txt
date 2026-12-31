cmake_minimum_required(VERSION 3.10)
project(NeonGraveEscape CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(SDL3 REQUIRED)

add_library(engine STATIC
    engine/src/Engine.cpp
    engine/src/Entity.cpp
    engine/src/Physics.cpp
    engine/src/Input.cpp
    engine/src/Collision.cpp
    engine/src/Scaling.cpp
)
target_include_directories(engine PUBLIC engine/include)
target_link_libraries(engine PUBLIC SDL3::SDL3)

add_executable(neon_grave_escape game/neon_grave_escape/main.cpp)
target_link_libraries(neon_grave_escape PRIVATE engine)
