# INVADERS — the CSC 581 Space Invaders assignment, on the Team 16 engine

CSC 581 Milestone 5, Section 4 ("Another Another Game"). A fixed shooter in the
Space Invaders genre: a turret holds the bottom of the screen against a
marching formation, across three waves and a final boss. The sprites, enemy
designs and boss are original; the genre mechanics (a formation that
moves across and down, a turret, destructible barriers) are the assignment's.

It is a standalone project. It imports the engine read-only with
`add_subdirectory()` and links the existing `engine` target. Nothing outside
`game/space_invaders/` was edited. It uses no Bubble Shooter code or build artifacts.

## Build, run, test

### Requirements

A C++17 compiler, CMake 3.16 or newer, pkg-config, SDL3, SDL3_image, ZeroMQ
(libzmq) and cppzmq. These are the engine's requirements. The game adds none of
its own. On macOS, Homebrew installs all of them:

```sh
brew install cmake pkg-config sdl3 sdl3_image zeromq cppzmq
```

It has only been built on macOS (Apple clang 21, CMake 4.4).

### Build and run

Run every command from the engine repository root, the folder that holds
`CMakeLists.txt`, `include/`, `src/` and `game/`.

```sh
# build
cmake -S game/space_invaders -B build/space_invaders
cmake --build build/space_invaders

# run
./build/space_invaders/bin/space_invaders

# test
ctest --test-dir build/space_invaders --output-on-failure
```

The game opens on its title screen. SPACE starts wave 1. The keys are under
[Controls](#controls).

The executable is **`build/space_invaders/bin/space_invaders`**. It loads no
files: every sprite is generated in code and the HUD uses SDL's built-in debug
font, so it runs from any working directory. Screenshots taken with `--shots`
go to `build/space_invaders/screenshots/` (the engine's `kit::SaveShot`
writes to `<executable dir>/../screenshots`).

### Command-line options

Options go after the run command, for example
`./build/space_invaders/bin/space_invaders --wave 4` starts at the boss.

| Flag | Meaning |
|---|---|
| `--wave N` | start at wave N (1–4; 4 is the boss), skipping the title |
| `--seed N` | another deterministic game (default 581) |
| `--w W --h H` | window size (default 1440×810; the world is always 1920×1080, fitted with the engine's proportional scaling) |
| `--fps N` | frame cap (engine `SetTargetFrameRate`, default 120) |
| `--demo` | autopilot demo: a bot plays through the real input path |
| `--demo-lose` | an autopilot that never fires (a defeat run) |
| `--shots` | with a demo, save screenshots at scripted moments |
| `--speed S` | game-time scale 0.5–2.0 (engine `Timeline::SetScale`) |
| `--quit-after S` | stop after S real seconds |
| `--stats` | start with the HUD's pool readout on (TAB toggles it) |

### Engine tests

To also build the engine's own headless tests and run them through CTest
(their sources and the engine's CMakeLists are not touched):

```sh
cmake -S game/space_invaders -B build/space_invaders/with_engine_tests -DSI_ENGINE_TESTS=ON
cmake --build build/space_invaders/with_engine_tests
ctest --test-dir build/space_invaders/with_engine_tests -L engine --output-on-failure
```

## Controls

| Key | Action |
|---|---|
| Left / Right | move the turret |
| Space | fire; hold to repeat at the weapon's rate |
| Left, Left (double tap) | dash left |
| Right, Right (double tap) | dash right |
| Left + Space (together) | strafe shot left (chord) |
| Right + Space (together) | strafe shot right (chord) |
| P | pause / resume |
| R | restart (from any state, including paused, victory and defeat) |
| Esc | quit |
| Tab | show / hide the pool readout in the HUD (off by default; display only) |

On the title screen, Space starts the game.

## Rules

- **Three lives.** A hit costs one. The turret is out for 1 s, then comes back
  in the middle with **2 s of protection**, shown by a pale blinking turret.
  Protection starts the moment the hit lands, so one burst of shots can never
  cost two lives. Shots that reach a protected turret are absorbed with a spark.
- **You lose** when the last life goes, or when any invader's bottom edge
  reaches the dashed **defense line** above the turret.
- **You win** by clearing three formation waves and then destroying the boss.
- **Barriers:** four, each built from 44 independent 14 px cells with 2 hit
  points. Shots from either side damage them. A destroyed cell is removed from
  the world, so the next shot really goes through the gap. Invaders that sink
  into a barrier eat through it. Barriers are rebuilt at every wave.
- **Firing:** one shot per 0.30 s (0.13 s with Rapid). Each press of Space
  fires **0.12 s after the key goes down** (one chord window, see below),
  then repeats while held. A quick tap still fires once, even if the key is
  already up when its press arrives. The first press after a start, resume or
  restart fires; a key held through one of those does not
  (see [Input hygiene](#pause-focus-loss-and-input-hygiene)).
- **Strafe shot (a chord):** press a direction and Space **together**, within
  0.12 s of each other, in either order. Instead of one straight shot, the
  turret fires three shots leaning that way (16°, 26° and 36° from vertical).
  That reaches invaders 150–400 px to the side without lining up under them.
  Rules:
  - **It replaces the normal shot.** The chord takes Space's press, so holding
    both keys afterwards does not auto-fire until Space is pressed again.
  - **0.9 s cooldown**, shown as the STRAFE meter under DASH.
  - **Rejected without cost:** inside the cooldown, outside combat, or when
    the shot pool cannot hold all three shots. The cooldown is untouched, and
    the press is given back as an ordinary shot.
  - Holding a direction and then pressing Space later is ordinary firing while
    moving. The keys must go down close together.
  - Feedback: pale-green shots, a muzzle flash and sparks in that direction.
- **Dash:** a double tap moves 280 px in 0.14 s, then a 1.1 s cooldown, shown
  in the HUD. Rules:
  - It never leaves the field: near a wall it travels only as far as the wall.
  - Against the wall, inside the cooldown, or while the turret is down, it is
    **rejected without consuming the cooldown**.
  - **No invulnerability.** The turret's hitbox for a frame covers everywhere
    it was during that frame, so a dash cannot jump over a shot between frames.
  - Feedback: white turret, afterimages, a burst at the start.

### Enemies

| Type | Look | HP | Points | Behaviour |
|---|---|---:|---:|---|
| Drone | green one-eyed orb | 1 | 10 | standard; straight shots |
| Lancer | orange downward arrowhead | 1 | 20 | **shooter**: chosen to fire 3× as often, shots 25% faster, aimed at the turret when in the formation's lowest row |
| Bulwark | violet armoured block | 3 | 30 | **armored**; its colour cracks toward red as it is worn down |
| The Warden (boss) | large grey warship | 40 | 1000 | see below |

### Formation rules

- It marches sideways and turns at a wall. On each wall crossing it **descends
  once** (26–30 px). Any overshoot is reflected back, so the distance travelled
  does not depend on frame rate. The next frame moves away from the wall, so it
  can never descend twice for one crossing.
- Its walls are computed from the **surviving** invaders, so an empty edge
  column does not stop it short.
- It **speeds up** as it thins (rising sharply near the end), never past the
  wave's limit. The march animation quickens with it.
- **Only the exposed bottom invader of each column fires**, so no shot starts
  behind a friendly ship. A chosen shooter **glows for 0.35 s** with a warning
  streak below it before firing. Shot intervals are ±20% of the wave's
  interval, and each wave caps how many formation shots can be in flight.

| Wave | Layout | Speed (px/s) | Fire interval | Shots in flight |
|---|---|---|---|---|
| 1 Scout Swarm | 4×10: Bulwarks over 3 rows of Drones | 42 → 260 | 1.25 s | 2 |
| 2 Lancer Patrol | 5×10: Bulwark, Lancer, Drone, Drone, Lancer | 52 → 290 | 1.00 s | 3 |
| 3 Iron Vanguard | 5×11: 2 Bulwark rows, Lancer, Drone, Lancer | 60 → 320 | 0.82 s | 4 |
| 4 The Warden | boss | — | — | — |

Each wave starts with a 2.2 s banner (nothing moves or fires, but the turret
can move). A cleared wave shows a 1.8 s banner and removes stray shots and
pickups. The next wave is built only after the old wave's objects are flushed
back to the pools.

### Boss phases

1. **Entering** (2.4 s): it slides in, shielded, and does not attack.
2. **Shielded:** the shield bubble is up and shots deflect with a cyan spark.
   It runs one attack, alternating:
   - **Fan volley.** Telegraph: 1 s of orange lines along every lane, with the
     escape route drawn as a green "GAP" wedge. Then 3 volleys (4 when
     enraged) of 9 orbs over ±50°, with two adjacent angles left out.
     Alternate volleys shift half a step, and the drawn wedge is the region
     clear of both.
   - **Rain lanes.** Telegraph: 1.2 s of red lanes with "!" markers and two
     adjacent green SAFE lanes. Then 1.4 s of bolts falling only inside the red
     lanes. The safe window is chosen within reach of the turret at normal speed
     during the warning (no dash needed).
3. **Vulnerable** (4.8 s, 3.6 s when enraged): the shield drops in a burst and
   the core pulses red ("CORE EXPOSED – FIRE!"). Each hit flashes it white and
   costs 1 HP. It fires only slow orbs aimed at the turret, which one step
   sideways dodges. It may drop a pickup as the shield falls, within the usual
   drop limits.
4. **Enraged** at half health: a warmer hull and an ENRAGED label, more volleys,
   denser rain and a shorter exposed window. The escape-route rules still apply.
5. **Defeated:** explosions for 2 s, then victory. +1000 points, awarded once.

### Pickups and upgrades

| Pickup | Effect | Stacking | Duration |
|---|---|---|---|
| Shield (S) | absorbs one hit (then 1 s of protection) | up to 2 charges; a third is worth 250 points | until used |
| Rapid (R) | fire interval 0.30 → 0.13 s | +8 s per pickup, capped at 12 s | 8 s |
| Spread (trident) | three-way shots (±9°), interval ×1.3 | +8 s per pickup, capped at 12 s | 8 s |

Rapid and Spread stack with each other. Their timers count **gameplay time in
combat only**: they stop while paused and during wave banners, and expire at
zero. The HUD shows seconds left and a bar.

Drops are bounded:
- At most one pickup falls at a time.
- At most three per wave.
- At least 7 s of gameplay time between drops.
- Each kill then rolls 7–8%.
- A full shield is never offered another shield.

Missed pickups are removed when they fall off the field.

### Scoring and HUD

Points come from enemy type (10 / 20 / 30), the boss (1000) and shield
overflow (250). The HUD shows:

- score and lives
- wave, its name, and enemies left with the current march speed (or the boss's
  health bar and phase)
- active upgrades with time left, and shield pips
- dash readiness or cooldown
- compact pool use, when TAB (or `--stats`) turns it on: the World's
  GameObject pool and the Projectile and Effect component pools, as the
  engine's `kit::PoolBar`, plus peak use, heap-object count, skipped effects
  and fps

The bottom bar has the controls on the left, as aligned key/action columns,
and the enemy legend on the right. There are title, pause,
victory and defeat screens.

The title and pause screens share one **rules card**. The objective sits
under the heading ("Clear 3 waves, then defeat the Warden. Lose all 3
lives, or let invaders reach the defense line, and the game ends."). Below
it are two panels:

- left: enemies with points, then pickups
- right: the basic controls (Move, Shoot), then the two special moves, each
  with its keys and one line on what it is for ("Double-tap to dart out of
  the way")

The card is meant to read like a game's instruction card, not a manual.
Each item gets a short line in plain words, with no timings, durations or
cooldowns ("for a short time", "need a moment to recharge"). Panels are
plain backings with no frames or divider rules. The exact numbers are in
the Rules section above.

SPACE - START GAME (P - RESUME when paused) stays at the bottom, and the
course credit is a small footer.

Headings and labels use the engine's pixel font (`kit::Text`). Sentences use
a small proportional pixel font drawn in the game's own code
(`src/BodyFont.cpp`): hand-drawn glyphs, 7 rows above the baseline and 2
below, drawn as filled rectangles snapped to whole screen pixels. No font
file or font library is used. Its sizes are multiples of 4/3 world units,
so in the default 1440x810 window every font pixel is exactly 1, 2 or 3
screen pixels.

## Engine integration

### Engine reuse table

| Game responsibility | Engine API used | Game-specific extension (and why) |
|---|---|---|
| Window, renderer, loop, frame cap, shutdown | `Engine::Init`, `Run`, `Stop`, `Shutdown`, `SetTargetFrameRate`, `GetScale` | — |
| One coordinate model | 1920×1080 design space, `Scaling` (proportional), `GetScale` | — |
| Gameplay time, pause, slow/fast | `Engine::GetGameTime()` `Timeline`: `Pause`/`Unpause`, `SetScale`; `dt` from `Run` | — |
| Menu keys (P, R, Esc), even while paused | `Input::IsKeyJustPressed` | — |
| Turret movement input | `InputEvents` (key changes → `input` events), `InputEvents::Apply` → `InputState` | — |
| Fire input | `ChordEvents::SetPresses(true)`: Space's one-shot action comes from the engine's `press` event | auto-repeat while held; a short buffer so a quick tap still fires; re-armed only by a fresh press after start, resume or restart |
| Strafe-shot chord | `ChordEvents` (`strafe_left` = Left+Space, `strafe_right` = Right+Space, 0.12 s window); the chord cancels its keys' waiting presses (`EventManager::Cancel`) | strafe rules: cooldown, all-or-nothing volley, rejected press given back as a normal shot |
| Double-tap dash | `SequenceEvents` (`dash_left` = Left,Left; `dash_right` = Right,Right; 0.25 s gap) on an `EventManager` | dash rules: bounds, cooldown, rejection without cost |
| Turret death and respawn | `RespawnEvents` (`death` → delayed `spawn` on the timeline), `Respawn`, `SpawnPoint`, `systems::PlaceAtSpawn` | lives, protection, defeat on the last life |
| Object ownership, deferred destruction | `World::TryCreate`, `Destroy`, `Flush`, `Find`, `Each`, `DestroyIf` | per-category spawn budget (below) |
| GameObject memory | `World::ReserveObjects(476, overflowToHeap=false)` | capacity planning; refusal handling |
| Component memory | `ReservePool<T>` for 15 types; `ENGINE_COMPONENT` on 7 game components | — |
| Pool reporting | `World::Objects().Stats()`, `PoolReportOf<T>`, `PoolReports`, `kit::PoolBar` | — |
| Moving shots, pickups, effects, turret | `systems::StepPhysics` (no Solid colliders, gravity off: pure integration) | — |
| Boss patrol | `PathMover` (Linear) + `systems::MovePaths` on a boss clock | slide-in by easing the path origin |
| Pickup collection | `Collider::Trigger` + `TriggerTracker` (Enter, filtered to the turret) | applied once (`collected` latch) |
| Invaders eating barriers | `Transform::Overlaps` | — |
| Projectile hits | (engine has overlap only) | **swept AABB, earliest hit, team filter** (`Sweep.cpp`) |
| Drawing objects, animation | `systems::Render` with a `Camera`, `TextureCache::Put`, `Renderable` (sprite sheets, tint, alpha, layers) | sprite sheets generated in code (`Sprites.cpp`) |
| HUD text, screenshots, flags | `kit::Text`, `kit::PoolBar`, `kit::SaveShot`, `kit::ArgInt/ArgDouble/ArgText/ArgFlag` | telegraph overlays, banners, menus (`View.cpp`) |
| Formation, waves, weapons, scoring, boss, barriers, pickups | — | game rules, by design (`Formation`, `Boss`, `Upgrades`, `Game`) |

**Why each extension exists:**

- **Swept hits.** The engine's collision helpers answer "do these boxes
  overlap now?" (`Transform::Overlaps`, `Collision::CheckCollision`,
  `FindTriggerContacts`), and `StepPhysics` adds push-out. A 1150 px/s shot
  moves 57 px in a capped 0.05 s frame, so an overlap test can skip a 14 px
  cell, and push-out would deflect a shot instead of stopping it.
  `StepPhysics` still moves every shot. `Sweep.cpp` then tests the whole path
  travelled that frame against every target and keeps the **earliest** valid
  impact (ties go to barriers, then to the lower id). That one rule makes
  barriers absorb shots first, stops a shot at its first impact, and gives the
  same answer at any frame rate.
- **Spawn budget.** The World pool is one hard limit for everything. Per-category
  shares (summing to the pool size) keep optional effects from taking the slots
  that shots, invaders or barriers need.
- **Fire arming.** The engine's `InputState` reports held keys. Requiring a
  fresh press is what stops a key held through a pause or restart from firing.

**Considered and not used:**

- `CollisionEvents` (shots resolve their own hits).
- `Entity`/`Collision` from Milestone 1 (superseded by the object model).
- Networking, replay, the job system and the background thread. Nothing in a
  single-player game on one thread needs them. Input, simulation and rendering
  all run on the main thread.

### Integration audit

- **Initialization.**
  1. `main` calls `Engine::Init` (1440×810 window), switches `Scaling` to
     proportional and sets the frame cap.
  2. `SpriteBank` builds every texture and hands it to a `TextureCache` with `Put`.
  3. `Game`'s constructor reserves memory **before any object exists**:
     `World::ReserveObjects(476, false)`, then `ReservePool<T>` for every
     component type.
  4. It then registers its handlers and builds the input pipeline.
- **Input and events.**
  - The game uses two `EventManager`s on the same game timeline:
    - **Input:** `input`, `sequence`, `press` and `chord` events. Cleared when
      the input pipeline is rebuilt.
    - **Gameplay:** `death` and `spawn`, so a pending respawn survives a pause.
  - Each frame:
    1. `InputEvents::Update` raises an event for every key that went down or up.
    2. The first `Handle()` applies `InputState` and records presses in
       `SequenceEvents`' history. `ChordEvents` notes when each key went
       down; when a chord's keys are all held and went down within 0.12 s of
       each other, it raises a `chord` event. It also raises a `press` for
       every key-down. Left, Right and Space are all chord keys, so their
       presses are raised **delayed by one window**.
    3. A second `Handle()` runs any `sequence` or `chord` event those raised,
       so a dash starts on the frame of the second tap and a strafe on the frame
       the chord completes. When a chord completes, `ChordEvents` cancels its
       keys' waiting presses from the queue, which is how the strafe replaces the
       normal shot.
  - **Space fires from the delayed `press`, not from the raw key-down.**
    - The `input` key-up only stops auto-repeat.
    - A press sets a short buffer (0.4 s), so a tap released before its press
      arrives still fires once.
    - Movement keeps reading `input` and never waits.
  - Sequence gaps are measured between the **key-down event times** on the
    manager's timeline. A held key, including OS key repeat, which does not
    change SDL's keyboard state, produces one down event and so is never a
    double tap.
  - The engine's `SequenceEvents` clears its history after a match, so a triple
    tap is one dash.
  - Handlers capture only `this` and look objects up by `ObjectId` every time.
  - `InputEvents`, `SequenceEvents` and `ChordEvents` are rebuilt only outside `Handle()`. A
    handler already selected by `Handle()` may still run after `Unregister`, so
    destroying them inside a handler would leave a dangling call.
- **Timelines.**
  - `Run`'s `dt` comes from the game timeline. Pausing it makes `dt` 0, stops
    the event timestamps (so no sequence or chord can complete, a waiting
    press waits, and so does the pending respawn) and freezes sprite animation (`systems::Render` is given game-time
    seconds).
  - `Game::Update` also returns at once while paused, so nothing moves, fires,
    ticks down or expires.
  - All gameplay timers count `dt`, which the engine caps at 0.05 s.
  - Tests use a `Timeline` anchored to a counter, which `Pause()` stops exactly
    the same way.
- **World ownership.**
  - The `Game` owns its `World`, and objects are destroyed only through
    `World::Destroy` (deferred).
  - A shot is marked `spent`, and an invader `dead`, the moment it is used.
    `Find()` already returns `nullptr` for destroyed objects, so nothing is
    damaged, scored or dropped twice in the frame before `Flush`.
  - `Flush` runs once at the end of every frame.
  - Wave changes and restarts destroy and flush the old objects before
    creating replacements. Ids are never reused, so an old id stays dead.
- **Pools.** See [Memory](#memory). Tests check that the pool and the budget
  agree slot for slot.
- **Rendering.**
  - Game objects are drawn by `systems::Render`. Each object's `Renderable` is
    set by the simulation: sprite, frames, tint, alpha, visibility, layer.
  - `View` adds only what is not an object: the starfield, field lines,
    telegraphs, HUD, banners and menus.
  - Everything is laid out in world units and multiplied by `GetScale()`.
- **Collision.** `StepPhysics` moves; `Sweep` finds hits; `TriggerTracker`
  finds pickups; `Transform::Overlaps` handles invaders against barriers.
  Teams filter targets: player shots hit barriers, invaders and the boss;
  enemy shots hit barriers and the turret.
- **Shutdown.**
  1. `Run` returns and the run summary (pool statistics included) is printed.
  2. The `Game` (and with it the World, its handlers and its event managers),
     then the `TextureCache`, then the `SpriteBank` (which destroys its
     textures) leave scope.
  3. Only after that does `Engine::Shutdown()` destroy the renderer.

## Memory

### Pool plan

The World's GameObject pool is one block of **476** slots, overflow **off**:
`TryCreate` returns `nullptr` when it is full, never `new`. The game splits it
into category shares:

| Category | Share | Basis |
|---|---:|---|
| Player | 4 | turret, shield ring, hidden spawn point (+1) |
| Invader | 60 | largest formation 5×11 = 55 |
| Boss | 4 | boss and its shield |
| Barrier | 180 | 4 × 44 = 176 cells |
| Player shot | 32 | ~0.7 s of flight ÷ 0.13 s rapid interval × 3 spread ≈ 17 |
| Enemy shot | 64 | an enraged fan (28) or a rain barrage (~22), plus stragglers |
| Pickup | 4 | at most 1 by rule; slack for tests |
| Effect | 128 | **optional** |

**Component pools** (`ReservePool<T>`). Each is sized for one per object that
may carry it, so none can overflow:

| Pool | Size |
|---|---:|
| Transform | 476 |
| Renderable | 476 |
| RigidBody | 232 |
| Projectile | 96 |
| Effect | 128 |
| BarrierCell | 180 |
| Invader | 60 |
| Collider | 4 |
| InputState | 4 |
| PathMover | 4 |
| Respawn | 4 |
| SpawnPoint | 4 |
| Pickup | 4 |
| PlayerShip | 4 |
| BossPart | 4 |

Component pools are process-wide; a second `Game` reuses them.

### What can fall back to the heap

- **GameObjects: never.** Overflow is off, so a full pool refuses.
- **Components.** The engine's `TypePool` always falls back to `::operator new`
  when a pool is full. It cannot be switched off, and the engine counts it as
  `heapLive`. The sizes above make that impossible here. The HUD shows the heap
  count and the tests assert it stays 0.

### Exhaustion

- **Effects:** an effect that finds its share full is skipped and counted
  ("fx skipped" in the HUD).
- **Shot volleys** are all or nothing. If the share (or the pool itself) cannot
  hold the whole volley, nothing is created, anything partly made is taken
  back, and **the cooldown is left ready**, so the turret fires the moment a
  slot frees. Nothing limited is ever consumed.
- **Enemy shots** that are refused are skipped and counted.

### Slot accounting

The budget counts a destroyed object's slot as **pending** until
`World::Flush()` actually frees it, so "there is room" is exact.

Pooled object storage does **not** eliminate all heap allocation. Still heap
allocated:

- each GameObject's component list (`std::vector`) and the World's `std::map`
  node per object
- event parameters (`std::map<std::string, Value>`) and the event queue
- `TriggerTracker`'s result vectors
- the column map in `ExposedShooters`
- SDL's own internals

The pools take the per-object storage (GameObjects and their components) off
the general heap. They do not make the game allocation-free.

## Pause, focus loss and input hygiene

- **P toggles pause from any combat state.** The title, victory and defeat
  screens do not pause.
- While paused, `Update` does nothing at all, and P, R and Esc still work
  because they are read with `Input::IsKeyJustPressed` every frame.
- **Losing window focus pauses the game** (`SDL_GetWindowFlags` without
  `SDL_WINDOW_INPUT_FOCUS`), and it stays paused until P. This is disabled in
  autopilot mode.
- **Resume, restart and start rebuild the input pipeline.** A new
  `InputEvents`, `SequenceEvents` and `ChordEvents` are created, and the new
  `InputEvents` immediately learns which keys are already down. The `down`
  events that raises, and any waiting `press`, are dropped before any handler
  sees them. As a result:
  - a key pressed during the pause is neither a shot, nor half of a double
    tap, nor half of a chord
  - a held movement key keeps moving at once (movement stays responsive)
  - firing needs a fresh press
- The same rebuild resets input history and handler registrations on every
  restart. Tests check the handler count stays constant over ten restarts.

## Tests

Eight headless test programs (no window, no SDL video) run through CTest.
Each uses fixed time steps, a deterministic seed and small predefined
scenarios, and tests observable behaviour (positions, counts, scores, states).

| Test | Checks | What it covers |
|---|---:|---|
| `si_formation_test` | 23 | bounds from survivors; reversal with one descent; overshoot of any size; 60 s march identical at 30 and 144 fps; an empty edge column lets it reach the wall; speed-up monotonic and capped; exposed-shooter choice per column |
| `si_sweep_test` | 17 | swept hits; no tunnelling over a 2000 px step; earliest target wins whatever the list order; barrier wins ties; team filtering; destroyed cells are gaps; same first hit at 20/30/240 fps; a dash's frame box |
| `si_upgrades_test` | 27 | stacking and caps; expiry at zero; rapid + spread together; shield charges and overflow points; drop gate limits; in-game expiry on gameplay time only (not while paused, not during banners) |
| `si_boss_test` | 24 | phase sequence and timings; deflect / damage / kill once / ignore; enrage; every attack telegraphed before its first shot (20 one-minute fights); every fan of 600 leaves a gap at least two turret-widths wide; the drawn wedge holds no orb; rain safe windows reachable from anywhere; over 1000 bolts, none in or grazing a safe lane; aimed orbs |
| `si_input_test` | 60 | movement and fire rate at 30 vs 144 fps; the first shot waits one chord window; **strafe chord**: Left+Space on one frame fires three leftward shots and no ordinary shot (the engine cancelled the waiting press), either key order within the window, not when the presses are 0.2 s apart or a direction was already held, a quick tap fires exactly once, cooldown and no-room rejections consume nothing and give the press back, rejected during the wave banner, cannot be completed across a pause, identical at 20/30/144 fps; double tap through `SequenceEvents`; held key, slow taps, mixed keys and long hold then re-press are not dashes; triple tap is one dash; cooldown rejection does not consume; wall rejection; dash ends at the wall; dash distance at 20/30/144 fps; no dash while down or on the title; Space on the title does not fire; pause freezes everything and raises no input events; keys from the pause are ignored on resume; held movement resumes at once; restart resets history; input, sequence, press and chord handler counts stay constant |
| `si_flow_test` | 60 | wave layouts (≥3 rows, 3 enemy types); intro, march and one descent; speed-up; two shots on one drone in one frame (one death, +10, one drop); a 3-hit Bulwark dies once; first impact only; barrier absorbs first and its gap lets the 9th shot through; no tunnelling at 6000 px/s and dt 0.05; enemy shots spare invaders; pickups once / missed cleanup; a burst costs one life; a respawn held through a pause; engine death count matches; shield charge; both defeats; wave transitions and scoring by type; boss deflect → exposed → +1000 once → victory; full restart from a paused mid-game state; determinism |
| `si_bodyfont_test` | 20 | the rules card's body font: a well-formed glyph table covering printable ASCII and the card's symbols (arrows, middle dot, em dash); proportional widths and descenders; UTF-8 decoding, including a cut-off sequence; measured width equals drawn width, span by span; the card's longest line fits its panel |
| `si_memory_test` | 30 | pools reserved first; every object in a pool slot, no heap components; budget equals pool; effects cannot starve shots; refused volleys consume nothing and are never partial; a full World pool is handled; deferred slot freed at `Flush` and reused under a new id; six full games with restarts: identical in-use count, peak within the pool, no heap |

The engine's own headless tests (`memory_test`, `input_test`, `event_test`,
`object_model_test`, `timeline_test`, `systems_test` and `collision_test`)
also run through CTest when the project is configured with
`-DSI_ENGINE_TESTS=ON` (see [Engine tests](#engine-tests)).

## Screenshots

These are in [`docs/screenshots/`](docs/screenshots/). `kit::SaveShot` saved
them from the real game window while the demo autopilot played
(`--demo --shots`). The autopilot presses keys through the same input path as
a player.

| File | Shows |
|---|---|
| `01_title.png` | the title screen and its rules card |
| `02_wave1_intro.png` | the wave 1 banner |
| `03_wave1_combat.png` | wave 1 in play |
| `04_dash.png` | a dash, with afterimages |
| `04b_strafe.png` | a strafe shot (the chord): three shots leaning to one side |
| `05_pause.png` | paused: the rules card again |
| `06_upgrade.png` | Rapid active, with the pool readout turned on |
| `06b_lancer_charge.png` | a Lancer glowing before it fires |
| `07_wave_clear.png` | the wave-clear banner |
| `08_wave2.png`, `09_wave3.png` | waves 2 and 3 (in wave 3 the turret has a shield ring) |
| `10_boss_intro.png` | the final wave banner for the Warden |
| `11_boss_fan_telegraph.png` | the fan volley warning with its GAP wedge |
| `12_boss_rain_telegraph.png` | the rain lanes warning with its SAFE lanes |
| `13_boss_vulnerable.png` | the exposed core, with a pickup falling |
| `14_victory.png`, `15_defeat.png` | the end screens |

## Rubric coverage (Section 4, plus Sections 1 and 2 in this game)

| Requirement | Where |
|---|---|
| Playable non-platformer on the existing engine | the whole project; links the unmodified `engine` target |
| At least one complete Space Invaders level | waves 1–3 and the boss |
| At least two rows of enemy ships at start | 4–5 rows (`si_flow_test`) |
| Ships move across and down | `Formation.cpp`, `si_formation_test`, `si_flow_test` |
| Turret moves and fires by keyboard | Left/Right/Space through `InputEvents` |
| Uses the engine's custom allocator in gameplay | `World::ReserveObjects` + `ReservePool<T>`; every object comes from a pool (`si_memory_test`) |
| Input sequence on keys already in use, through the event system, distinct action | Left,Left / Right,Right → `SequenceEvents` → `sequence` event → dash (`si_input_test`) |
| Input chord on keys already in use, through the event system, distinct action | Left+Space / Right+Space → `ChordEvents` (presses on) → `chord` event → strafe volley that replaces the shot (`si_input_test`) |
| Beyond the rubric | barriers, three enemy types, three waves, a two-attack boss, pickups, dash rules, pool HUD |

## Known limitations

- **Moving targets.** A sweep tests a shot's path against each target's
  end-of-frame box. Invaders and the boss move at most a few pixels a frame at
  60 fps (≤16 px at the 0.05 s cap), so this is an approximation, but the
  turret uses its full frame box.
- **Shot vs shot.** Player shots do not cancel enemy shots.
- **Pickups at low frame rates.** Pickups use the engine's overlap triggers. At
  very low frame rates a dash could pass over a pickup in one frame (it only
  costs a bonus).
- **Fast double taps.** Input is polled once a frame (`SDL_GetKeyboardState`),
  so a press and release inside a single frame is not seen. A double tap needs
  roughly two frames between presses.
- **Every shot waits 0.12 s.** Space is a chord key, so each press waits one
  chord window in case a chord is coming. That is the cost of letting the
  chord replace the shot (the engine's design for chord presses). Held
  movement is unaffected.
- **Accidental strafes.** Starting to move and pressing Space within 0.12 s
  of each other is a chord. Inside the cooldown such a chord is rejected and
  fires an ordinary shot instead, so no press is lost.
- **Accidental dashes.** Double-tap detection is press-to-press within 0.25 s,
  so tapping a direction twice quickly to nudge will dash. That is inherent to
  the mechanic.
- **Pool refusal counter.** `World::TryCreate` returns `nullptr` without
  calling `Allocate()`, so the pool's own `refused` counter stays 0. The game
  counts refusals itself (budget and stats).
- **Platform and features.** No audio. Single-player. Built and run only on
  macOS.

## Files

| Path | What |
|---|---|
| `CMakeLists.txt` | standalone project: engine via `add_subdirectory`, `si_logic`, `si_view`, the executable, tests |
| `src/Layout.hpp` | the one coordinate model; enums; `Rect` |
| `src/Config.hpp/.cpp` | enemy stats, wave table, every tunable |
| `src/GameComponents.hpp` | `Invader`, `Projectile`, `BarrierCell`, `Pickup`, `Effect`, `PlayerShip`, `BossPart` (all `ENGINE_COMPONENT`) |
| `src/SpawnBudget.hpp/.cpp` | per-category shares of the GameObject pool |
| `src/Sweep.hpp/.cpp` | swept hit detection |
| `src/Formation.hpp/.cpp` | bounds, march, speed, exposed shooters |
| `src/Upgrades.hpp/.cpp` | upgrades, drop gate |
| `src/Boss.hpp/.cpp` | boss phases, attacks, escape-route geometry |
| `src/Game.hpp/.cpp` | the simulation: world, events, states, rules |
| `src/Palette.hpp` | team colours, sprite names |
| `src/Sprites.hpp/.cpp` | procedural sprite sheets |
| `src/View.hpp/.cpp` | HUD, telegraphs, banners, menus, the rules card |
| `src/BodyFont.hpp/.cpp` | the rules card's proportional body font (hand-drawn glyphs, drawn as rectangles) |
| `src/Autopilot.hpp/.cpp` | demo bot and screenshot script |
| `src/main.cpp` | engine setup, menu keys, focus pause, shutdown order |
| `tests/*.cpp` | the eight test programs; `TestHarness.hpp` |
| `docs/screenshots/` | screenshots of every feature |
