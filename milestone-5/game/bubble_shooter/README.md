# Bubble Shooter

A complete one-level Bubble Shooter for CSC 581 Milestone 5, built on the Team 16 engine as a
standalone project. The engine is imported read-only: nothing outside `game/bubble_shooter/`
was edited.

![The rules card shown at launch](docs/screenshots/00_rules_card.png)

## Build, run, test

### Requirements

A C++17 compiler, CMake 3.16 or newer, pkg-config, SDL3, SDL3_image, ZeroMQ (libzmq) and cppzmq.
These are the engine's requirements. The game adds none of its own. On macOS, Homebrew installs all of them:

```sh
brew install cmake pkg-config sdl3 sdl3_image zeromq cppzmq
```

It was built and run on macOS (Apple clang 21, CMake 4.4, SDL 3.4).

### Build and run

Run every command from the engine repository root, the folder that holds `CMakeLists.txt`, `include/`,
`src/` and `game/`.

```sh
# build
cmake -S game/bubble_shooter -B build/bubble_shooter
cmake --build build/bubble_shooter

# run
./build/bubble_shooter/bin/bubble_shooter

# test
ctest --test-dir build/bubble_shooter --output-on-failure
```

The game opens on its rules card. SPACE starts the level. The keys are under [Controls](#controls).

Options go after the run command. The most useful ones:

| Flag | Meaning |
|---|---|
| `--no-intro` | skip the rules card and start playing at once |
| `--w W --h H` | window size (default 1600×900). The 1920×1080 design space scales to fit. |

The full list is under [Command-line options and fixtures](#command-line-options-and-fixtures).

### Build details

| Output | Path |
|---|---|
| The game | `build/bubble_shooter/bin/bubble_shooter` |
| Game tests | `build/bubble_shooter/bin/bubble_logic_test`, `build/bubble_shooter/bin/bubble_game_test` |
| Screenshots (`kit::SaveShot`) | `build/bubble_shooter/screenshots/` |
| The engine's own build | `build/bubble_shooter/engine/` |

- **Engine import.** `game/bubble_shooter/CMakeLists.txt` imports the engine with `add_subdirectory(../.. <build>/engine)` and links `engine`. It sets the engine's `ENGINE_EXTRAS` option OFF from the outside, so `scene_demo` and `net_bench` are not built.
- **Engine tests.** These are opt-in and build in their own folder, leaving the engine's configuration untouched:

  ```
  cmake -S game/bubble_shooter -B build/bubble_shooter/engine_tests -DBUBBLE_BUILD_ENGINE_TESTS=ON
  cmake --build build/bubble_shooter/engine_tests --target memory_test input_test event_test object_model_test timeline_test
  ctest --test-dir build/bubble_shooter/engine_tests -R engine_
  ```

- **Launch directory.** The game loads no files at run time: every texture is generated in memory, and all text uses the engine's pixel font (`kit::Text`, SDL's built-in debug font). It therefore runs the same from any directory. Screenshots go next to the executable's folder (`<exe>/../screenshots`).

## Controls

| Key | Action |
|---|---|
| LEFT / RIGHT (hold) | Turn the launcher. A tap turns 55°/s for fine aim; holding ramps up to 150°/s over 0.35 s. Both held: no turning. |
| SPACE | Fire |
| LEFT + RIGHT together (within 0.15 s) | Precision mode: the input chord |
| P | Pause / resume. While paused, the rules card is shown, and SPACE also resumes. |
| R | Restart the level |
| ESC | Quit |
| TAB | Show / hide the memory pool readout (bottom right). Off by default; display only. |

**Starting.** The game opens on a **rules card** in two columns:
- **Left, playing:** the goal and danger line, a key/action table of the controls, and the board rules (with the four colour symbols).
- **Right, special mechanics:** precision mode on a tinted panel, with the normal and precision guides pictured side by side beneath it; then the special bubbles, and scoring with combos.

Nothing runs while the card is up: no descent, no aiming. The brightest element is **SPACE — START GAME**: that press starts the game and does not also fire. ESC quits; every other key waits.

The same card returns whenever you pause (P), with **SPACE — RESUME**: P or SPACE resumes, and that SPACE does not fire. A restart (R) goes straight back into play. `--no-intro` skips the card at launch.

**The playing screen is minimal.** It shows only the board and:
- the score, plus `xN COMBO` while a combo of 2 or more is running;
- the next-drop countdown, and the precision status (READY, ON with seconds left, or RECHARGE);
- the current and next bubble at the launcher;
- a two-line key hint, and a dim two-line readout of the engine pools.

Losing window focus pauses the game.

## Rules

### Board and shooting

- **Starting board.** The board is a hexagonal grid with 12 cells in even rows and 11 in odd rows; odd rows are shifted right by one radius. The level starts with six staggered rows (69 bubbles): four colours, five armored bubbles and four bombs, from a fixed template coloured by the seed (default 581).
- **Aiming and the guide.** The launcher aims up to 78° either side of straight up. The guide shows the path with one wall reflection, about 650 units long.
- **Flight.** A shot flies at 1500 units/s and reflects off the side walls with an equal angle.
  - It stops at the first bubble it touches (centres 0.85 diameter apart, so it can slip through a gap one bubble wide) or at the ceiling.
  - Contact is computed analytically along the ray, so no frame rate or speed can carry a shot through a bubble.
- **Attaching.** The shot attaches to the nearest *legal* cell: empty, inside the board, and either in row 0 or next to an occupied cell.
  - Ties go to the lower row, then the lower column.
  - Occupied cells are never overwritten and no cell lies outside the walls.
  - If no legal cell exists within two diameters, the shot **fizzles**: it is removed, attaches nowhere, scores nothing and resets the combo. The first cell considered is the one under the shot, which no earlier contact can have filled, so in normal play a fizzle needs the grid filled past the danger line: the game is already lost.
- **Matching.** A connected group of 3 or more ordinary bubbles of the shot's colour pops.
- **Drops.** After every removal from a shot, the bubbles no longer connected to row 0 drop. They leave the grid immediately and fall as visual effects, which never count for matching or the danger line.

### Descent, victory, defeat

- **Descent.** Every 15 s of game time the board, together with its ceiling, slides down one row (over 0.35 s). Each descent shortens the next period by 0.75 s, down to 8 s. A bar under the ceiling and the HUD show the countdown.
- **Victory**: the board is empty. +500 points.
- **Defeat**: any attached bubble touches the red danger line. This happens through descent, or through a shot that attaches across the line without making a match.
- **After the game ends**, firing, aiming, descent and pause stop. R restarts and ESC quits.

### Special bubbles

| Bubble | Look | Rules |
|---|---|---|
| **Armored** | Steel, rivets, a slot; cracked after the first hit | No colour: never part of a match. Starts with 2 armor. It loses **1 armor per shot** that touches it directly or makes a match next to it, at most 1 per shot however many popped bubbles touch it. At 0 it breaks (removed, 40 points). Any bomb blast destroys it outright, without also damaging it. It drops like any bubble when cut off. |
| **Bomb** | Black, orange rim, a burst | No colour. A bomb **explodes** when a shot touches it, when a match pops next to it, or when another bomb's blast reaches it. An explosion removes the bomb and all six neighbouring cells, whatever is in them; bombs caught in the blast chain. Each bomb explodes once. A bomb that drops does not explode. |
| **Bomb shot** | Black, gold rim | Loaded only when the board has no coloured bubble left. It never attaches. Where it lands, it blasts the six neighbouring cells and anything it touched directly, and sets off any bomb among them. This makes a board of only specials always clearable. |

Resolution order, once per shot:
1. Attach the shot and find its colour group.
2. Set off the bombs (touched, or next to the popped group) and chain them.
3. Damage armor (touched, or next to the group) unless it was blasted.
4. Remove every affected bubble once.
5. Drop what no longer hangs from the ceiling.
6. Score.

### The shot queue

The launcher shows the current shot and the next one.
- Colours are drawn only from the colours still on the board.
- After each shot, a queued colour that has left the board is replaced (current first).
- With one colour left, every shot is that colour. With only specials left, both slots hold bomb shots.

### Scoring and combo

| Removal | Points |
|---|---|
| A bubble of a matched group | 10 |
| A bubble removed by a blast (including the bomb itself) | 15 |
| An armored bubble broken | 40 |
| A dropped bubble | 20 |

- **Combo.** A shot that removes at least one bubble (popped, blasted, broken or dropped) is *successful* and increases the combo by 1. Any other resolved shot, including one that only cracks armor, resets the combo to 0. Descent does not affect the combo; restart resets it.
- **Shot score.** Points × min(combo, 5), using the combo after this shot. Two successful shots in a row score ×1 then ×2; a miss in between resets the next one to ×1.
- **Clearing the board** adds a flat 500.

### Precision mode (the input chord)

LEFT and RIGHT each turn the launcher on their own. Pressed together they raise the engine's
`chord` event, `"precision"`, and that turns on **precision mode** for 6 s:

- the descent countdown runs at ×0.35;
- the aiming guide extends to 3 reflections and up to 3200 units, and shows a ghost of the landing cell.

After the 6 s it recharges for 12 s. Precision mode does **not** slow the engine timeline, the
projectile, aiming or input; the tests check each of these.

- **Once per chord.** The engine's `ChordEvents` fires once per press of the pair, never while the keys stay held.
- **Rejections change nothing.** A chord while active, recharging, paused, after the game ended, or during a lockout is rejected. It shows "NOT READY", is counted, and consumes nothing: no charge is used and no duration restarted.
- **Held aiming never triggers it.** A chord needs both keys to go down within 0.15 s of each other. A key held to aim was pressed long before, so holding LEFT and later tapping RIGHT never activates precision. When both are held, the launcher does not turn.
- **The chord replaces its keys' own action.** The engine cancels the chord keys' waiting `press` events. The game also returns the aim to where it was when the first key went down, so the chord's first 0.15 s of turning is undone.
- **Stale input.** After a restart or a focus loss, chords are refused until both aim keys have been seen released. A chord that started before a restart (LEFT held through R, then RIGHT) cannot activate. A restart pressed in the same frame as a chord or fire wins, and nothing else happens that frame.

### Pause and restart

- **Pause.** P pauses the engine's game timeline itself, so the engine's `dt` is 0, and shows the rules card (P or SPACE resumes). Descent, precision, the projectile, effects and aiming all stop. Firing and chords are refused.
- **Restart.** R resets everything:
  - the board (the same level), the projectile and effects;
  - score, combo and timers (descent and precision);
  - the queue (the same shot sequence, so a restart is a true retry);
  - the aim, and the pause.

## Memory: allocator configuration

Everything gameplay creates comes from engine pools reserved before the first object exists:

| Pool | Capacity | When full |
|---|---:|---|
| Board `World` GameObjects (`ReserveObjects(224, false)`): bubbles, the projectile, 7 static pieces | 224 | **Hard limit**. `TryCreate` returns null: firing is refused with the queue, score and combo unchanged ("JAMMED"). A level that does not fit stops cleanly and says so. |
| Effects `World` GameObjects (`ReserveObjects(192, false)`): pop rings, shards, falling bubbles | 192 | **Hard limit**. The effect is skipped and counted; the game is unaffected (tested). |
| `Transform`, `Renderable` (`ReservePool`) | 416 each | Engine `TypePool`: falls back to `new` (there is no hard-limit option) |
| `Bubble` / `Projectile` / `Fx` / `RigidBody` | 216 / 4 / 192 / 192 | as above |
| `Launcher` / `InputState` | 2 / 2 | as above |

- **Capacity sizing.**
  - The grid holds at most 207 cells. 207 + 1 projectile + 7 static pieces = 215 ≤ 224, so a full grid always fits.
  - Component pools are sized to cover their hard-limited object pools. Their heap fallback therefore never happens with one game running: the HUD and logs show `heap 0`, and the tests assert it.
  - Component pools are process-wide, so they are reserved once per process and never replaced while components are alive.
- **Deferred destruction.** `World::Destroy` only marks an object, and the slot comes back at `Flush()`, which the game calls once at the end of every frame.
  - The grid index stores `ObjectId`s, so nothing holds a pointer across frames.
  - Restart destroys every bubble, the shot and every effect, then flushes *before* building the new board, so the slots are reused. Over 30 scripted and 60 tested restarts, pool use returned to the same value every time and peak use never exceeded one level plus one shot.
- **No allocation at attach time.** When a shot attaches, its projectile object becomes the bubble (the `Projectile` component is swapped for `Bubble`), so attaching never needs a new pool slot.
- **What pooling does not cover.**
  - Pooling places the `GameObject` and component objects themselves in the pools. Allocations inside them still use the heap: each `GameObject`'s component `std::vector`, the `World`'s `std::map` node per object, strings longer than the small-string buffer, and the `EventManager`'s queue and event parameters.
  - So do the vectors the game builds per frame (the sweep's occupied-cell list, the guide's path).
  - The game makes no claim that pooling removes these.
- **Refusal counts.** `World::TryCreate` checks for room before allocating, so the World pools' `PoolStats::refused` never counts these refusals. The game keeps its own counts ("fire refused", "fx skipped").

## Rubric coverage

| Requirement | Where |
|---|---|
| A playable non-platformer on the engine | This game: `Engine`, `World`, events, pools, rendering systems |
| At least one complete level | The default level; win by clearing, lose at the danger line |
| ≥ 2 colours, ≥ 2 layers at start | 4 colours, 6 rows (`bubble_game_test`: "The level at start") |
| Bubbles lowered periodically | Descent every 15 s down to 8 s (test "Descent"; screenshot 06) |
| Launcher rotates and fires by keyboard | LEFT/RIGHT/SPACE through `InputEvents` and `press` events |
| Defeat when bubbles touch the bottom line | Danger line (tests "Defeat"; screenshot 10) |
| Uses the custom allocator | Hard-limited `World` pools for bubbles, shots and effects; `ReservePool` for 8 component types |
| A chord through the event system, of keys that already act | LEFT+RIGHT through `ChordEvents`; LEFT and RIGHT each turn the launcher |
| Distinct behaviour on the chord | Precision mode: slow descent, extended guide with a landing ghost; never the same as turning |

## Tests

`ctest` runs the game's two headless test programs.

- `bubble_logic_test`: hex neighbours and row parity, groups, connectivity and drops, attachment and occupied-cell protection, bomb chains, wall reflection, tunnelling at huge step sizes, earliest contact, the sweep against a brute-force stepped reference at 39 angles, frame-size independence.
- `bubble_game_test`, on a deterministic counter-driven timeline:
  - the rules card (nothing runs, only SPACE/ESC act, the starting SPACE does not fire; SPACE resumes from pause without firing);
  - the level, firing, victory, defeat (descent and attachment), descent geometry;
  - armored and bomb rules, special-only endgames, the queue, score and combo;
  - pause, restart and stale input, the chord through the real event pipeline (once per chord, rejections, cooldown, effects and non-effects);
  - pool exhaustion (board and effects), 60 restarts with shots in flight, and 400 random shots with invariant checks after each;
  - identical results at 20, 30 and 144 fps.

The engine's `memory_test`, `input_test`, `event_test`, `object_model_test` and `timeline_test` can also be built and run through this project (see [Build details](#build-details)).

Each `--script` (see [Command-line options and fixtures](#command-line-options-and-fixtures)) plays the real window with scripted keys. The keys go through the same input, chord and press events as real keys. The screenshots below come from these runs.

## Screenshots

All of these were captured from the running game by `kit::SaveShot` during the scripted runs; copies are in `docs/screenshots/`:

| File | Shows |
|---|---|
| `00_rules_card.png` | The rules card at launch, including precision mode |
| `01_start.png` | The level at start: the minimal playing screen |
| `02_aim_guide_one_reflection.png` | The guide with one wall reflection |
| `03_projectile_after_wall_bounce.png` | A shot in flight after reflecting |
| `04_precision_mode.png` | Precision: the extended guide and landing ghost; countdown ×0.35 |
| `05_paused_rules_card.png` | Paused: the rules card again |
| `06_after_descent.png` | After one descent: the lowered ceiling, a cracked armored bubble |
| `07_bomb_chain.png` | A three-bomb chain mid-explosion |
| `08_special_only_bomb_shots.png` | A board of only specials: bomb shots loaded |
| `09_victory.png`, `10_defeat.png` | The end overlays |
| `11_after_30_restarts.png` | Pool use after 30 restarts |

## Command-line options and fixtures

```
bubble_shooter [--seed N] [--w W --h H] [--level default|nearwin|danger|specials|endgame]
               [--script intro|tour|victory|defeat|specials|endgame|restarts] [--quit-after S]
               [--no-focus-pause] [--no-intro]
```

The fixture levels are small predefined boards for checking states quickly:
- `nearwin`: one shot from victory.
- `danger`: one descent from defeat (3 s period).
- `specials`: a bomb straight above the launcher.
- `endgame`: only specials.

Each `--script` plays and saves screenshots. Scripted runs skip the rules card, except `intro`. Use it with its matching `--level` (`victory`↔`nearwin`, `defeat`↔`danger`; `tour` and `restarts` use the default level).

## Known limitations

- **Text.** All text is SDL's 8×8 debug font through the engine's `kit::Text`, scaled; the rules card draws it one glyph at a time for tighter spacing. It is readable but pixelated, and slightly soft at non-integer window scales.
- **Keyboard only.** There is no mouse aiming.
- **Descent and the guide.** The board slides while a shot is in flight; collision always uses the current board position, so a shot fired just before a descent lands where the moved board is, not where the guide showed.
- **One level.** Restart replays the same level and the same shot sequence; `--seed` gives another colouring of the same template.
- **One game per process.** The component pools are sized for one game; several games alive at once in one process (only the tests do this) can overflow the small `Launcher`/`InputState` pools to the heap. The tests give each game its own scope where they measure this.
- **Fizzles.** A shot fizzles (no legal cell) only when the grid is full down to its last row, which is past the danger line. So it is covered by `ChooseAttachCell` tests rather than in play.

## Files

```
game/bubble_shooter/
  CMakeLists.txt          standalone project: imports the engine, game targets, tests
  README.md               this file
  src/BubbleConfig.hpp    every tuning number and pool capacity
  src/GameComponents.hpp  Bubble, Projectile, Launcher, Fx (ENGINE_COMPONENT)
  src/HexGrid.*           cells, neighbours by row parity, the one coordinate model
  src/Board.*             cell -> ObjectId index over a World; groups, connectivity, attachment, chains
  src/ShotPhysics.*       analytic swept circle, wall reflection (projectile and guide)
  src/BubbleGame.*        rules, input/event pipeline, pools, timers, effects
  src/BubbleTextures.*    procedural sprites, registered with TextureCache
  src/BubbleRenderer.*    systems::Render, launcher, guide, minimal HUD, rules card, end card
  src/CardText.*          the card's text: the pixel font with tighter letter spacing
  src/DemoScript.*        scripted play and fixture levels
  src/main.cpp            Engine, Scaling, the loop, focus, screenshots
  tests/                  bubble_logic_test, bubble_game_test, TestSupport.hpp
  docs/screenshots/       captured screenshots
```
