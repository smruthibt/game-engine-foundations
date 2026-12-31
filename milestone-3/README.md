# Clockwork Dash

**Smruthi Bangalore Thandava Murthy** · Unity ID: sbangal6 · Team 16

A multiplayer time-trial platformer built on Team 16's component-based engine, and the
benchmark code behind the performance results in `report_sbangal6.pdf`.

| Folder | Contents |
| --- | --- |
| `engine/` | The team engine: object model, systems, networking, snapshots and its own tests |
| `game/clockwork_dash/` | The game: course, race rules, client-server and peer-to-peer modes, tests |
| `benchmark/` | The benchmark harness and analysis tools that produced Section 3 and Appendix B |

## Requirements

CMake 3.16+, a C++17 compiler, SDL3, SDL3_image, libzmq, cppzmq and pkg-config.
On macOS: `brew install cmake sdl3 sdl3_image zeromq cppzmq pkg-config`.

## Build

From this folder:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 6
```

## Run the game

**Solo practice:**

```sh
./build/clockwork_dash
```

**Client-server.** Start the server first, then one client per player, each in its own terminal.
The server has no window. Repeat the client command for up to four players.

```sh
./build/clockwork_dash server
./build/clockwork_dash client
./build/clockwork_dash client
```

**Peer-to-peer.** No server. Start each peer in its own terminal, in any order. Add `--id 2` and
`--id 3` for four players, or omit `--id` to take a free slot.

```sh
./build/clockwork_dash peer --id 0
./build/clockwork_dash peer --id 1
```

All processes run on the same computer. If the default ports (base 8650) are busy, add the same
`--port-base 9000` to every command in the session. Binary full snapshots are the default; add
`--encoding text` or `--delta on` to every endpoint to change them. Click a window to control its
player.

## Controls and rules

| Key | Action |
| --- | --- |
| A/D or Left/Right | Move |
| Space, W or Up | Jump |
| R | Restart your own run |
| Esc | Quit |

After a three-second countdown, pass the three checkpoints in order and reach the finish gate.
Falling, saws and live electric barriers send you back to your latest checkpoint while your timer
keeps running. Jump onto ledges from the side. Bump a copper ledge from below to reveal a potion
that makes you bigger and faster for seven seconds. Landing on another runner's head removes their
boost.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

This runs the gameplay tests and the live client-server and peer-to-peer multiplayer tests. The
engine's own tests build with `-DENGINE_TESTS=ON` and run from the `build` folder.

## Reproduce the benchmark

The harness compiles the engine and game sources above, unmodified. A full run of the four
comparisons in the report takes several hours; keep the computer on AC power and otherwise idle.

```sh
cmake -S benchmark -B benchmark/build -DCMAKE_BUILD_TYPE=Release
cmake --build benchmark/build -j 8
./benchmark/build/rerun_faults
python3 benchmark/tools/campaign.py create --name final
python3 benchmark/tools/campaign.py run --name final --suites faults,smoke,validation,primary
python3 benchmark/tools/analyze.py --name final
python3 benchmark/tools/audit_primary.py --name final
python3 benchmark/tools/report_tables.py --name final
```

Results are written to `benchmark/results/final/`. The report uses the primary suite: four
comparisons, nine conditions, ten seed-matched runs per side (720 runs). `analyze.py` needs
matplotlib.
