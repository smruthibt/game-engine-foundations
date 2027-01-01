# CSC 581 Milestone 5: individual submission

Smruthi Bangalore Thandava Murthy (sbangal6), Team 16

| Path | What it is |
|---|---|
| `report_sbangal6.pdf` | My write-up. Section 2 explains how to build and run both games. |
| `engine/` | The Team 16 engine, the same files as the team submission |
| `game/bubble_shooter/` | My second game, Bubble Shooter |
| `game/space_invaders/` | My third game, Invaders, for the Space Invaders assignment |

Each game folder has its own README with the controls, the rules and more build options.

## Build and run (macOS)

Run these from this folder, `milestone-5`.

```sh
brew install cmake pkg-config sdl3 sdl3_image zeromq cppzmq

cmake -S game/bubble_shooter -B build/bubble_shooter
cmake --build build/bubble_shooter
./build/bubble_shooter/bin/bubble_shooter

cmake -S game/space_invaders -B build/space_invaders
cmake --build build/space_invaders
./build/space_invaders/bin/space_invaders
```

Both games open on a rules card. Press Space to start.

To run the tests:

```sh
ctest --test-dir build/bubble_shooter --output-on-failure
ctest --test-dir build/space_invaders --output-on-failure
```

## About the report

The report was written for the version I handed in. Two things have changed here since then:

- I removed unused and repeated code from both games, so the line counts in Section 7 are slightly
  higher than what is here now. The games play the same.
- Section 2.3 builds Clockwork Dash, my Milestone 4 platformer, from `game/clockwork_dash`. That
  copy is gone, because the game lives in [milestone-4](../milestone-4). The exact version I
  compared against is in
  [the earlier commit](https://github.com/smruthibt/game-engine-foundations/tree/0541632/milestone-5/game/clockwork_dash).
