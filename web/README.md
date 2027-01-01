# Browser versions

This folder builds the games for the browser, along with
[the site they're on](https://smruthibt.github.io/game-engine-foundations/).

It compiles the same C++ code as the desktop games, using Emscripten. Browsers don't support
everything the engine uses, so a few small files in `shims` stand in for networking, threads,
image loading and frame timing. That's why Towerfall and Clockwork Dash are solo only here.

Milestone 3 isn't included because Milestone 4 has the newer version of Clockwork Dash.

## Building

On a Mac, from the main folder of the repo:

```sh
brew install emscripten cmake
./web/build.sh
python3 -m http.server 8000 --directory web/dist
```

Then open http://localhost:8000.

## Publishing

`./web/publish.sh` puts the built site on the `gh-pages` branch, which GitHub Pages serves.

## What's here

- `site`: the home page and the page the games run on
- `shims`: the stand-ins for what browsers don't have
- `CMakeLists.txt`: how each game is compiled
