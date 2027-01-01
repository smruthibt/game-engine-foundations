# Browser builds of the games (solo play only). Use web/build.sh.
# The milestone sources are compiled as they are, except for one edit to
# Milestone 2's Engine.cpp, explained below. web/shims replaces what a browser
# does not have.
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

# Builds the engine in DIR, using the shims and any extra files given in place
# of the engine's own files with the same names.
function(add_web_engine NAME DIR)
    set(REPLACEMENTS shims/Network.cpp shims/JobSystem.cpp ${ARGN})
    file(GLOB SOURCES "${DIR}/src/*.cpp")
    foreach(FILE ${REPLACEMENTS})
        get_filename_component(FILE_NAME "${FILE}" NAME)
        list(REMOVE_ITEM SOURCES "${DIR}/src/${FILE_NAME}")
    endforeach()
    add_library(${NAME} STATIC ${SOURCES} ${REPLACEMENTS})
    target_include_directories(${NAME} PUBLIC "${DIR}/include" shims)
endfunction()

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

# Milestone 2. Towerfall runs its simulation on a background thread, which
# GitHub Pages cannot support, so a copy of Engine.cpp calls it once per frame.
file(READ "${REPO}/milestone-2/src/Engine.cpp" ENGINE_CPP)
string(REPLACE "SpawnWorker(running, gameTime, backgroundUpdate)"
               "SpawnWorker(running, gameTime, nullptr)" PATCHED "${ENGINE_CPP}")
string(REPLACE "        Input::Update();\n        update(dt);"
               "        Input::Update();\n        if (backgroundUpdate) backgroundUpdate(dt);\n        update(dt);"
               PATCHED "${PATCHED}")
if(NOT PATCHED MATCHES "gameTime, nullptr" OR NOT PATCHED MATCHES "if \\(backgroundUpdate\\) backgroundUpdate")
    message(FATAL_ERROR "milestone-2/src/Engine.cpp has changed; update the web build's edits")
endif()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/m2/Engine.cpp" CONTENT "${PATCHED}")
add_web_engine(engine_m2 "${REPO}/milestone-2" "${CMAKE_CURRENT_BINARY_DIR}/m2/Engine.cpp")
target_compile_definitions(engine_m2 PRIVATE WEB_ENGINE_M2)
file(GLOB TOWERFALL_SOURCES "${REPO}/milestone-2/game/src/*.cpp")
add_web_game(towerfall engine_m2 ${TOWERFALL_SOURCES})

# Milestone 4
add_web_engine(engine_m4 "${REPO}/milestone-4/engine")
file(GLOB CLOCKWORK_SOURCES "${REPO}/milestone-4/game/clockwork_dash/*.cpp")
list(FILTER CLOCKWORK_SOURCES EXCLUDE REGEX "tests\\.cpp$")
add_web_game(clockwork_dash engine_m4 ${CLOCKWORK_SOURCES})

# Milestone 5
add_web_engine(engine_m5 "${REPO}/milestone-5/engine")

foreach(GAME bubble_shooter space_invaders)
    file(GLOB GAME_SOURCES "${REPO}/milestone-5/game/${GAME}/src/*.cpp")
    add_web_game(${GAME} engine_m5 ${GAME_SOURCES})
endforeach()
