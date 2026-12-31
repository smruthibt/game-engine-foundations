#pragma once

#include "engine/NetScene.hpp"

namespace clockwork {

constexpr float LEVEL_WIDTH = 6400.0f;
constexpr float LEVEL_HEIGHT = 900.0f;
constexpr float FLOOR_Y = 740.0f;
constexpr int CHECKPOINTS = 3;
constexpr int DEFAULT_PORT = 8650;
constexpr uint32_t RESTART = 1u << 8;
constexpr uint32_t DASH = 1u << 9;          // held while the "dash" input chord is (GameEvents.hpp)
constexpr float DASH_SPEED = 1150.0f;       // about 2.9x running speed
constexpr float DASH_SECONDS = 0.16f;       // about 180px along the ground
constexpr float DASH_COOLDOWN = 0.9f;       // from the start of one dash to the next
constexpr float RUNNER_WIDTH = 44.0f;
constexpr float RUNNER_HEIGHT = 60.0f;
constexpr float BOOST_SECONDS = 7.0f;
constexpr float RESPAWN_SECONDS = 0.75f;   // a death's spawn event waits this long on the Timeline
constexpr float PROTECTION_SECONDS = 0.75f; // after a spawn, hazards cannot touch the runner
constexpr float COG_RUST_SECONDS = 10.0f;   // an unclaimed fallen cog rusts away after this long
constexpr float COG_BOOST_SECONDS = 20.0f;  // grabbing a fallen cog: the potion's boost, for longer than a potion gives
constexpr float COG_SIZE = 36.0f;

class RaceEvents; // GameEvents.hpp: the race's collisions, deaths and spawns as events

// Game-owned components extend the engine registry; engine code is unchanged.
struct Racer : engine::Component {
    ENGINE_COMPONENT(Racer)
    float elapsed = 0;
    float countdown = 3;
    float protection = 0;
    int checkpoint = 0;
    bool finished = false;
    bool down = false;        // between a death event and its spawn event: held still
    bool restartHeld = false; // server-only edge latch
    void Write(engine::Writer &w) const override;
    void Read(engine::Reader &r) override;
};

struct Checkpoint : engine::Component {
    ENGINE_COMPONENT(Checkpoint)
    int order = 1;
    int spawn = 101;
    void Write(engine::Writer &w) const override { w.I32(order); w.I32(spawn); }
    void Read(engine::Reader &r) override { order = r.I32(); spawn = r.I32(); }
};

struct Hazard : engine::Component {
    ENGINE_COMPONENT(Hazard)
    enum class Type : uint8_t { Saw, Electric };
    enum class Phase : uint8_t { Off, Warning, Active };
    Type type = Type::Saw;
    Phase phase = Phase::Active;
    float offset = 0;
    float angle = 0;
    void Write(engine::Writer &w) const override;
    void Read(engine::Reader &r) override;
};

struct Finish : engine::Component { ENGINE_COMPONENT(Finish) };

// A recent head bump on a ledge, replicated so every client shows the pop.
struct Impact : engine::Component {
    ENGINE_COMPONENT(Impact)
    float amount = 0;
    void Write(engine::Writer &w) const override { w.F32(amount); }
    void Read(engine::Reader &r) override { amount = r.F32(); }
};

// A ledge drawn as bricks until a runner first bumps it from below. That opens it for
// everyone and puts one diamond potion on top, for whichever runner touches it first.
struct PotionPlatform : engine::Component {
    ENGINE_COMPONENT(PotionPlatform)
    bool opened = false;
    bool taken = false;
    void Write(engine::Writer &w) const override { w.Bool(opened); w.Bool(taken); }
    void Read(engine::Reader &r) override { opened = r.Bool(); taken = r.Bool(); }
};

// The diamond potion's effect: faster running on the ground and a bigger body, for
// BOOST_SECONDS, ended early by dying, restarting or being stomped.
struct Boost : engine::Component {
    ENGINE_COMPONENT(Boost)
    float remaining = 0; // seconds left; 0 = a normal runner
    float stomped = 0;   // brief marker after losing the boost to a stomp
    void Write(engine::Writer &w) const override { w.F32(remaining); w.F32(stomped); }
    void Read(engine::Reader &r) override { remaining = r.F32(); stomped = r.F32(); }
};

// A fallen cog (FallenCogs.hpp): every death drops one where the runner fell, and the
// first runner to touch it gets a long boost. Replicated like the course, so every
// client draws it; `age` turns it from brass to rust.
struct Cog : engine::Component {
    ENGINE_COMPONENT(Cog)
    int from = -1;  // the owner whose runner dropped it
    float age = 0;  // seconds since it fell
    void Write(engine::Writer &w) const override { w.I32(from); w.F32(age); }
    void Read(engine::Reader &r) override { from = r.I32(); age = r.F32(); }
};

// Push back after a head bump: input is ignored briefly and the runner drops straight down.
struct Knockback : engine::Component {
    ENGINE_COMPONENT(Knockback)
    float remaining = 0;
    float cooldown = 0;
    void Write(engine::Writer &w) const override { w.F32(remaining); w.F32(cooldown); }
    void Read(engine::Reader &r) override { remaining = r.F32(); cooldown = r.F32(); }
};

// A short burst along the ground, set off by the "dash" input chord (Down with a
// direction). Whoever simulates the runner starts one dash per press of DASH, in the
// direction held (or the way it faces), and ends it early if the runner leaves the
// ground, so a dash never stretches a jump across a pit. Speed only: no protection.
struct Dash : engine::Component {
    ENGINE_COMPONENT(Dash)
    float remaining = 0;
    float cooldown = 0;
    int direction = 1;
    bool held = false; // simulating endpoint's edge latch, not sent
    void Write(engine::Writer &w) const override { w.F32(remaining); w.F32(cooldown); w.I32(direction); }
    void Read(engine::Reader &r) override { remaining = r.F32(); cooldown = r.F32(); direction = r.I32(); }
};

void RegisterComponents();
void BuildCourse(engine::World &world);
// Benchmark scaling: adds `moving` moving platforms and `statics` ledges, built exactly
// like the course's own, at the same generated positions every run.
void AddBenchObjects(engine::World &world, int moving, int statics);
engine::GameObject &AddPlayer(engine::World &world, int owner);
engine::GameObject *Player(engine::World &world, int owner);
void Restart(engine::World &world, engine::GameObject &player);
void UpdateHazards(engine::World &world, double seconds);
bool HitsHazard(const engine::Transform &player, const engine::Transform &area, const Hazard &hazard);
void GiveBoost(engine::GameObject &player, float remaining = BOOST_SECONDS);
void RemoveBoost(engine::GameObject &player);

// What a meeting, a death and a spawn do to a runner. ResolveCourse applies them at once
// when it has no RaceEvents; with one, the event handlers apply them (GameEvents.cpp).
void BumpLedge(engine::GameObject &runner, engine::GameObject &ledge);
void StompRunner(engine::GameObject &stomper, engine::GameObject &under);
void KnockOut(engine::GameObject &runner); // a death: effects end and the runner is held still
void Revive(engine::GameObject &runner);   // a spawn: moving again, briefly protected

// `race`, when given, turns the course's collisions, deaths and spawns into events
// (the game always passes one). Without it the course resolves at once, as in
// Milestone 3: the benchmarks and the gameplay tests of the course's rules run that way.
void ResolveCourse(engine::World &world, const engine::ObjectFilter &authority = {},
                   RaceEvents *race = nullptr);
void Step(engine::World &world, float dt, double &seconds,
          const engine::ObjectFilter &authority = {}, RaceEvents *race = nullptr);
engine::NetOptions NetworkOptions();
engine::Server::Config ServerConfig(int port);
engine::Client::Config ClientConfig(int port);
SDL_Color PlayerColor(int owner);
// Where an opened potion platform's potion sits: centred on top of it.
engine::Transform PotionArea(const engine::Transform &platform);

// Renders game art from the same engine components used by physics/networking.
void Draw(engine::World &world, SDL_Renderer *renderer, const engine::Camera &camera,
          int owner, bool connected, bool practice, double seconds, float respawnFlash);

// What the replay overlay shows (RaceReplay::View(), RaceReplay.hpp).
struct ReplayView {
    bool recording = false;
    float held = 0;         // seconds on tape
    bool playing = false;
    bool killCam = false;   // started by the local runner's death, not by a key
    bool paused = false;
    float speed = 1;
    float progress = 0;     // 0..1 through what is playing
    float position = 0;     // seconds into it
    float length = 0;       // seconds being played
    std::string event;      // a recorded event playback just raised again, for a moment
};
// The recording light while live; while playing, the replay frame, title, the event
// just replayed, progress and controls. Drawn after Draw().
void DrawReplay(SDL_Renderer *renderer, const ReplayView &view);
// A banner for a grabbed cog (CogNews(), FallenCogs.hpp), shown while `secondsLeft` > 0.
void DrawCogNews(SDL_Renderer *renderer, const std::string &text, float secondsLeft);
// A view of a replayed world centred on `owner`'s runner, within `live`'s bounds. The
// recorded world holds only networked objects, so it has no camera of its own.
engine::Camera ReplayCamera(engine::World &world, int owner, const engine::Camera &live);

} // namespace clockwork
