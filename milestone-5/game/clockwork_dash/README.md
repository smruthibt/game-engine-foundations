# Clockwork Dash

A side-scrolling platform race for one to four runners through a clockwork city.
The course is four decks separated by pits. On the way are saws that sweep back and
forth, electric barriers that switch on and off, moving platforms, and ledges hiding
potions. There are three checkpoints and a finish gate. Bump a potion ledge from below
to open it, and grab the potion for seven seconds of speed and size. Land on another
runner's head to stomp them, which ends their boost. Saws, live barriers and pits all
kill: the runner goes down and respawns at its last checkpoint 0.75 s later. Every
death drops a brass cog where the runner fell: the first runner to touch it gets a
twenty-second boost, and an untouched cog rusts away after ten seconds.

The game is built on the team engine in `engine/`. For Milestone 4, its collisions,
deaths, spawns, input, chords, networking and replays all run through the engine's
event system. See [How the game uses the engine](#how-the-game-uses-the-engine) below.

## Build and run

You need SDL3, SDL3_image and ZeroMQ. On macOS:
`brew install sdl3 sdl3_image zeromq cppzmq`. From the repository root:

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build -j 4
./build/clockwork_dash                      # solo practice
```

The top-level game configuration disables the engine's optional demo, benchmark
and test targets when their sources are absent from the supplied engine package.
The engine library is built unchanged. The game's own tests remain enabled.

| Mode | Command |
| --- | --- |
| Practice, solo | `./build/clockwork_dash practice` |
| Client-server race | `./build/clockwork_dash server`, then `./build/clockwork_dash client` in each window (`--host HOST` for another computer) |

The client-server race is the mode that shows networked events (Part 1.2).
`--port-base N` (default 8650) lets several races run on one machine.
`./build/clockwork_dash --help` lists every flag.

## Controls

| Key | Action |
| --- | --- |
| A / D or ← / → | run |
| Space, W or ↑ | jump |
| S + A/D or ↓ + ←/→, pressed together | dash: a short burst along the ground (an input chord) |
| R | new run |
| P | play the replay tape (the last 8 s), or stop it |
| O | pause or resume the replay |
| 1 / 2 / 3 | replay at 0.5x / 1x / 2x |
| L | stop recording (keeping the clip), or start a fresh one |
| A run or jump key, during a replay | skip it |
| Esc | quit |

## How the game uses the engine

| Rubric item | In the game | Code | Write-up figures |
| --- | --- | --- | --- |
| Input events | Every key that goes down or up becomes an `input` event. Handling it updates the runner's intent, which is copied onto the runner each frame. No gameplay code reads SDL events. | `LocalInput`, `GameEvents.cpp` | 2, 3, 10, 11 |
| Input chord | The engine's `ChordEvents` raises a `chord` named `dash` when Down and a direction go down within 0.2 s of each other. The handler holds the `DASH` button, and the simulation turns it into a dash. | `LocalInput`, `Dash` in `Game.cpp` | 2, 3 |
| Collision events | Physics reports contacts, and the course adds hazards and stomps. Each becomes one `collision` event per meeting. The handler decides what it means: a ledge hit from below knocks the runner back and opens a potion, landing on a runner is a stomp, and touching a hazard raises a `death`. | `RaceEvents` | 4 |
| Death events | Raised by hazards and by the pit, through the engine's `RespawnEvents`. Handling a death counts it, ends any boost, holds the runner still and schedules the `spawn`. | `RaceEvents`, `KnockOut` | 5, 6 |
| Spawn events | A spawn raised 0.75 s after the death, on the game's `Timeline`. It stands the runner on its checkpoint with brief protection. | `RaceEvents`, `Revive` | 9 |
| Networked events | In client-server mode, R raises `race_restart_request`, which goes to the server. The server checks that the request came from the runner's owner, restarts the run and broadcasts a `race_notice`. Deaths, spawns and race-changing collisions are broadcast as notices too. A client's death notice flashes its screen and starts its kill cam. | `ServerRaceNetwork`, `NETWORK_EVENTS.md` | 6, 8, 9, 12, 14 |
| Fallen cogs (the game's own idea) | A death's handler drops a cog and schedules its `cog_rust` 10 s later on the `Timeline`. Taking the cog cancels that event, removes the cog and gives a 20 s boost. `cog_drop`, `cog_taken` and `cog_rust` reach clients as notices, and the replay names them. | `FallenCogs` | 13-16 |
| Replay (581) | The race is recorded from the start, keeping the last 8 s. The local runner's death schedules a `replay_play` for the last 3 s at 0.5x, 0.4 s later: the kill cam. P, O, 1-3 and L raise the replay events by hand. In practice, the race freezes while a replay plays. In a network race it goes on. | `RaceReplay` | 7, 8, 10, 11 |

Each window, and the server, has one `EventManager`, and the game's `Timeline` stamps
its events. In practice, the window simulates its own runner, so the
race's collision, death and spawn events are raised and handled locally. In
client-server mode, the server simulates and the clients hear about the results as
`race_notice` events. A notice never re-runs physics on a client. `NETWORK_EVENTS.md`
gives the details, including which events each side may send.

## Replay

`RaceReplay.hpp` wraps the engine's `ReplayRecorder` and `ReplayPlayer`. Everything goes
through events:

- `replay_record_start` is raised when the race starts. L raises `replay_record_stop`,
  or `replay_record_start` again.
- **Kill cam.** When the local runner's death is handled, a `replay_play` for the last
  3 s is raised 0.4 s later on the game's `Timeline`, so the replay includes the runner
  going down. The event asks for `speed` 0.5, so the 3 s play in slow motion over 6 s
  (1, 2 and 3 still change the speed, and a run or jump key skips it). In practice the trigger is the `death` event. In a client,
  it is the server's `race_notice` of kind `death`.
- **Keys.** P, O, 1-3 and L are ordinary bound keys. Their `input` events raise
  `replay_play`, `replay_stop`, `replay_pause`, `replay_resume` and `replay_speed`.
- **What freezes.** In practice, the game's `Timeline` is paused during playback, so the
  race and the spawn that is due both wait. Playback runs on a separate real-time clock,
  so pausing the game does not pause it. A network race cannot be paused for one player,
  so it carries on and recording continues.
- **Overlay.** Recorded events are raised again on the player's own `EventManager` as
  playback reaches them. The overlay names them ("DEATH: SAW", "COLLISION: BUMP"), and
  the live game never sees them.
- **Skipping.** A run or jump key skips a replay, but only after 0.3 s, so keys mashed
  at the moment of death do not skip the kill cam.

## Fallen cogs

`FallenCogs.hpp` turns every crash into something for the runners behind it.

- **Drop.** Its handler for `death` runs after `RaceEvents` has knocked the runner
  down, so the runner is still where it fell. It creates a networked `cog` object
  there (hovering at running height over a pit), raises `cog_drop`, and schedules
  `cog_rust` 10 s later with `RaiseAfter`. A paused game holds that event, like a spawn.
- **Take.** After each step, the first racing runner touching a cog takes it. The
  pending `cog_rust` is cancelled with `Cancel`, the cog is removed, the runner gets
  twenty seconds of the potion's boost (topping up a shorter one), and `cog_taken`
  is raised. A banner says who took whose cog.
- **Rust.** An untouched cog's `cog_rust` comes due and removes it. Its colour turns
  from brass to rust on the way, and it blinks for its last two seconds.
- **Network.** The server makes the cogs, and clients receive them in the world
  snapshots like the course. `ServerRaceNetwork` turns `cog_drop`, `cog_taken` and
  `cog_rust` into `race_notice`s. Replays record the cogs and name the cog events.
- Practice and client-server races both have cogs.

## Debugging and demo flags

| Flag | Effect |
| --- | --- |
| `--event-log` | Prints every event raised and handled, with its priority, age, source, time and parameters. A chain of events has no stack trace, so this is the way to follow one. |
| `--keys "D@3-6,Space@4.2-4.4"` | Holds each key from one time to another, in seconds since the window opened. Scripted keys go through the engine's `InputEvents` like real ones. |
| `--seconds N --screenshot PATH` | Ends the run after N seconds and saves a PNG 0.1 s before that. |
| `--shot-at T` | Takes that screenshot T seconds in instead, so a window can keep running after it. |
| `--replay-after N` | Raises `replay_play` N seconds in. |

## Screenshots

`screenshots/` holds the write-up's figures and the logs behind its listings. All of them
come from client-server races with scripted keys. Two scripts make them, both run from the
repository root after building.

- `sh game/clockwork_dash/take_screenshots.sh` takes the single-window figures. These are
  frames that the game saves itself, in races with a headless server and two clients.
- `python3 game/clockwork_dash/take_grid_figures.py [scene ...]` takes the rest. It runs a
  headless server and up to four clients, tiled on the screen at the same size. When a
  chosen line appears in a client's `--event-log` output, it captures the whole screen with
  macOS `screencapture`, cuts each game window out along its own outline and deletes the
  full-screen capture, so nothing else on the desktop is kept. It also stamps every line
  that every process prints with one shared clock and writes a merged log per scene. It
  needs macOS, Pillow and the Screen Recording permission for the app that runs it. Do not
  type while it runs, because the focused game window would get the keys.

Some captures are bursts (`_0`, `_1`, ...), because a downed runner blinks. The write-up
uses the frame in which every window shows it.

| Write-up | File |
| --- | --- |
| Figure 1 | `start_dash_start_grid.png` |
| Figure 2 | `fig02_dash_chord.png` |
| Figure 3 | `start_dash_dash_1_grid.png` |
| Figure 4 | `fig03_collision_bump.png` |
| Figure 5 | `fig04_death.png` |
| Figure 6 | `saw_death_3_grid.png` |
| Figure 7 | `fig05_killcam.png` |
| Figure 8 | `saw_killcam_8_grid.png` |
| Figure 9 | `saw_spawn_0_grid.png` |
| Figure 10 | `fig07_replay_half_speed.png` |
| Figure 11 | `replay_recoff_P1.png`, `replay_play_P1.png`, `replay_paused_P1.png`, `replay_fast_P1.png` |
| Figure 12 | `restart_restart_0_grid.png` |
| Figure 13 | `cogs_cogdrop_grid.png` |
| Figure 14 | `cogs_cogtaken_0_grid.png` |
| Figure 15 | `fig11_cog_taken.png` |
| Figure 16 | `rust_age_0_P1.png`, `rust_age_1_P1.png`, `rust_age_2_P1.png`, `rust_rusted_P1.png` |
| Listings 1-5 | Lines from `start_dash.log`, `saw.log`, `restart.log`, `replay.log`, `cogs.log` and `rust.log` |
| Listing 6 | `tests_gameplay.txt` and `tests_network.txt`, the output of the two test programs |

## Tests

`ctest --test-dir build --output-on-failure` runs the two game suites below.
The supplied engine package does not include its standalone test sources. Old
engine test binaries left in an existing build directory are not evidence for
this engine version. The multiplayer suite needs local TCP sockets and reports
a skip, rather than a pass, when the environment prohibits them.

| Test | Covers |
| --- | --- |
| `clockwork_gameplay` | The course rules, the dash chord, the replay (kill cam, freezing, every key, skipping, recording by hand, a client's kill cam), collisions, deaths and spawns as events, and fallen cogs (drop, rust, a take cancelling the rust, two runners on one cog) |
| `clockwork_multiplayer` | A real server and clients: restart requests, ownership checks, forged events rejected, notices, and every client seeing a cog drop and be taken |

## Files

| File | Contents |
| --- | --- |
| `main.cpp` | Modes, the frame loop, flags |
| `Game.hpp/.cpp` | Components, the course, the race rules, `Step` |
| `GameEvents.hpp/.cpp` | `LocalInput` (input and chord events), `RaceEvents` (collision, death, spawn), `ServerRaceNetwork` |
| `RaceReplay.hpp/.cpp` | Recording, the kill cam, the replay keys |
| `FallenCogs.hpp/.cpp` | Fallen cogs: dropped by deaths, rusted by a delayed event, taken by touch |
| `Draw.cpp` | All drawing, including the replay overlay |
| `Bench.cpp`, `bench_experiments.py` | Milestone 3 performance experiments |
| `NETWORK_EVENTS.md` | The networked event protocol |
