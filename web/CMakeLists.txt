# Browser builds of the single-player games. Use web/build.sh.
# The milestone sources are compiled unchanged; web/shims replaces what a
# browser does not have.
cmake_minimum_required(VERSION 3.16)
project(GameEngineFoundationsWeb CXX)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Configure with emcmake; see web/build.sh")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(REPO "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

add_compile_options(--use-port=sdl3 -fexceptions)
add_link_options(--use-port=sdl3 -fexceptions)

function(add_web_game NAME ENGINE)
    add_executable(${NAME} ${ARGN} shims/FramePacing.cpp)
    target_link_libraries(${NAME} PRIVATE ${ENGINE})
    target_link_options(${NAME} PRIVATE
        -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536
        -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=1048576
        -sEXIT_RUNTIME=1 -sENVIRONMENT=web
        -Wl,--wrap=SDL_RenderPresent)
endfunction()

# Milestone 1
file(GLOB ENGINE_M1_SOURCES "${REPO}/milestone-1/engine/src/*.cpp")
add_library(engine_m1 STATIC ${ENGINE_M1_SOURCES})
target_include_directories(engine_m1 PUBLIC "${REPO}/milestone-1/engine/include")
add_web_game(neon_grave_escape engine_m1 "${REPO}/milestone-1/game/neon_grave_escape/main.cpp")

# Milestone 5
file(GLOB ENGINE_M5_SOURCES "${REPO}/milestone-5/engine/src/*.cpp")
list(REMOVE_ITEM ENGINE_M5_SOURCES
    "${REPO}/milestone-5/engine/src/Network.cpp"
    "${REPO}/milestone-5/engine/src/JobSystem.cpp")
add_library(engine_m5 STATIC ${ENGINE_M5_SOURCES} shims/Network.cpp shims/JobSystem.cpp)
target_include_directories(engine_m5 PUBLIC "${REPO}/milestone-5/engine/include" shims)

foreach(GAME bubble_shooter space_invaders)
    file(GLOB GAME_SOURCES "${REPO}/milestone-5/game/${GAME}/src/*.cpp")
    add_web_game(${GAME} engine_m5 ${GAME_SOURCES})
endforeach()
