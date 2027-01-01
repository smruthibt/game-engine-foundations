#!/bin/sh
# Builds the browser versions of the games into web/dist.
# Needs Emscripten and CMake: brew install emscripten cmake
set -e
cd "$(dirname "$0")"

emcmake cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4

rm -rf dist
mkdir -p dist/games dist/img dist/fonts
cp site/*.html site/*.css site/*.js dist/
cp site/img/* dist/img/
cp site/fonts/* dist/fonts/
cp ../milestone-5/game/bubble_shooter/docs/screenshots/02_aim_guide_one_reflection.png dist/img/bubble_shooter.png
cp ../milestone-5/game/space_invaders/docs/screenshots/03_wave1_combat.png dist/img/space_invaders.png
for game in neon_grave_escape towerfall clockwork_dash bubble_shooter space_invaders; do
    cp "build/$game.js" "build/$game.wasm" dist/games/
done

echo "Done. To try it: python3 -m http.server 8000 --directory web/dist"
