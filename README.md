# Game Engine Foundations

Coursework for CSC 581 (Game Engine Foundations) by Smruthi Bangalore Thandava Murthy.
It follows a C++17 game engine, built on SDL3 and ZeroMQ, through five milestones, along
with the games made on it.

**Credits:** the engine was built by Team 16: Smruthi, Dilip and Swetha. The games and
reports are my own individual work.

![Invaders, wave 1](milestone-5/game/space_invaders/docs/screenshots/03_wave1_combat.png)

## Milestones

| Milestone | Game | New in the engine |
| --- | --- | --- |
| [1](milestone-1/) | Neon Grave Escape | Entities, physics, input, collision, scaling |
| [2](milestone-2/) | Towerfall, multiplayer arena archery | Timelines, job system, client-server and peer-to-peer networking |
| [3](milestone-3/) | Clockwork Dash, multiplayer platform race | Component-based object model, systems, serialization, snapshots |
| [4](milestone-4/) | Clockwork Dash, extended | Event manager, networked events, replays |
| [5](milestone-5/) | Bubble Shooter and Invaders | Memory management, GameKit |

## Layout

Each milestone is self-contained, because each game builds against that milestone's engine.

- `game/`: the game source, with its tests where it has them
- `engine/`: the engine source (in Milestone 2 it is `include/` and `src/`)
- `report_sbangal6.pdf`: my individual report
- `team-engine/`: the team's engine submission, in Milestones 2 and 3 only, where it differs
  from the copy my game uses

Milestone 3 also has `benchmark/`, the networking benchmark harness and analysis scripts.
The team's engine design documents are the PDFs inside the `engine/` and `team-engine/` folders.

## Build and run

Install the dependencies (macOS):

```sh
brew install cmake pkg-config sdl3 sdl3_image zeromq cppzmq
```

Run these from the repository root:

| Game | Build | Run |
| --- | --- | --- |
| Neon Grave Escape | `cmake -S milestone-1 -B build/m1 && cmake --build build/m1` | `./build/m1/neon_grave_escape` |
| Towerfall | `cmake -S milestone-2 -B build/m2 && cmake --build build/m2` | `./build/m2/game/towerfall --mode solo` |
| Clockwork Dash (M3) | `cmake -S milestone-3 -B build/m3 && cmake --build build/m3` | `./build/m3/clockwork_dash` |
| Clockwork Dash (M4) | `cmake -S milestone-4 -B build/m4 && cmake --build build/m4` | `./build/m4/clockwork_dash` |
| Bubble Shooter | `cmake -S milestone-5/game/bubble_shooter -B build/bubble && cmake --build build/bubble` | `./build/bubble/bin/bubble_shooter` |
| Invaders | `cmake -S milestone-5/game/space_invaders -B build/invaders && cmake --build build/invaders` | `./build/invaders/bin/space_invaders` |

Milestones 2 to 5 have tests, for example `ctest --test-dir build/m4 --output-on-failure`.

To build `milestone-3/team-engine` alone, add `-DENGINE_EXTRAS=OFF`; the submission does not
include its demo source.
