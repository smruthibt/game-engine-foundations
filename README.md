# Game Engine Foundations

**[Play the games in your browser](https://smruthibt.github.io/game-engine-foundations/)**

My work from CSC 581, where we built a 2D game engine in C++ with SDL3 and ZeroMQ and then
made games with it.

The engine was built by me, Dilip and Swetha (Team 16). The games are my own.

There are 5 games here: Neon Grave Escape, Towerfall, Clockwork Dash, Bubble Shooter and
Invaders.

![Invaders](milestone-5/game/space_invaders/docs/screenshots/03_wave1_combat.png)

## What's here

- **[Milestone 1](milestone-1):** Neon Grave Escape, a platformer. The engine had basic physics, input and collision.
- **[Milestone 2](milestone-2):** Towerfall, a multiplayer archery game. We added networking and timelines.
- **[Milestone 3](milestone-3):** Clockwork Dash, a multiplayer platform race. We moved to a component-based object model.
- **[Milestone 4](milestone-4):** Clockwork Dash again, now with events and replays.
- **[Milestone 5](milestone-5):** Bubble Shooter and Invaders. We added memory management.

Each folder has the engine as it was at that point, the team's engine write-up and my report.

The [web](web) folder builds the browser versions of the games and the site they're on.

## Running the games

All 5 games run [in the browser](https://smruthibt.github.io/game-engine-foundations/), with
nothing to install. Towerfall and Clockwork Dash are solo only there. For multiplayer, or to run
any game on your own computer, build them like this.

On a Mac, install these first:

```sh
brew install cmake pkg-config sdl3 sdl3_image zeromq cppzmq
```

Then, to play Invaders:

```sh
cd milestone-5
cmake -S game/space_invaders -B build/space_invaders
cmake --build build/space_invaders
./build/space_invaders/bin/space_invaders
```

For Bubble Shooter, replace `space_invaders` with `bubble_shooter`.

For milestones 1 to 4, run this inside the milestone folder:

```sh
cmake -S . -B build
cmake --build build
```

Then start the game:

- Milestone 1: `./build/neon_grave_escape`
- Milestone 2: `./build/game/towerfall`
- Milestones 3 and 4: `./build/clockwork_dash`

### Multiplayer

Towerfall and Clockwork Dash can have up to 4 players, each in their own window. Start the server
in one terminal, then run the client command in a new terminal for each player.

Towerfall, from `milestone-2`:

```sh
./build/game/towerfall --mode server
./build/game/towerfall --mode client
```

Clockwork Dash, from `milestone-4`:

```sh
./build/clockwork_dash server
./build/clockwork_dash client
```

## Controls and rules

The controls and rules for each game are in [HOW_TO_PLAY.md](HOW_TO_PLAY.md).
