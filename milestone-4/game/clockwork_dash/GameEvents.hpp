#pragma once

#include "Game.hpp"
#include "engine/EventSystems.hpp"

#include <functional>
#include <set>
#include <vector>

namespace clockwork {

// Server-centric gameplay messages. Notifications carry results; only the server
// executes restart requests. The scene and manager must outlive this binding.
inline constexpr const char *RESTART_REQUEST = "race_restart_request";
inline constexpr const char *RACE_NOTICE = "race_notice";
// ShareEvents names outbound types; the server separately validates incoming requests.
// Clients send requests up and the server broadcasts notices down, so a request
// reaches the server only, never the other clients.
std::vector<engine::EventType> ClientRequestEvents();   // for SceneClient::ShareEvents
std::vector<engine::EventType> ServerBroadcastEvents(); // for SceneServer::ShareEvents
// Whether a client received this event from the server, rather than raising it itself.
bool FromServer(const engine::Event &e);
class ServerRaceNetwork {
public:
    ServerRaceNetwork(engine::SceneServer &scene, engine::EventManager &manager);
    ~ServerRaceNetwork();
    ServerRaceNetwork(const ServerRaceNetwork &) = delete;
    ServerRaceNetwork &operator=(const ServerRaceNetwork &) = delete;
private:
    engine::EventManager &manager;
    std::vector<engine::EventManager::HandlerId> handlers;
};

// The keys the game reads: the engine's defaults (A/D or the arrows run, Space/W/Up
// jump, S/Down is Down), plus R for a new run, and the replay keys (P, O, L, 1-3), which
// press no button: their input events drive the replay (RaceReplay.hpp).
std::vector<engine::KeyBinding> KeyBindings();

// What a collision with `other` on `side` means in the race: "hazard", "stomp", "bump",
// or "" for a meeting that is physics' business alone (a landing, a wall).
std::string MeetingOf(const engine::GameObject &other, const std::string &side);

// The engine's ChordEvents name for Down pressed with a direction (S+A, S+D, Down+Left,
// Down+Right) within DASH_CHORD_SECONDS of each other.
inline constexpr const char *DASH_CHORD = "dash";
inline constexpr double DASH_CHORD_SECONDS = 0.2;

// Milestone 4: the local runner's controls go through the event system. The engine's
// InputEvents raises an "input" event whenever a bound key goes down or up; this
// class's handler turns those events into the runner's intent (the buttons held), and
// Apply() puts that intent on the runner.
//
// The handler does not write the runner's InputState itself because in client-server
// mode that component belongs to the server: every snapshot overwrites the runner with
// the server's copy. An input event arrives only when a key changes, so a snapshot
// landing between a key press and the server hearing of it would erase the press. The
// handler owns the intent, and the world's copy is refreshed from it every frame.
//
// Input chords: the engine's ChordEvents watches the same input events and raises a
// "chord" event named DASH_CHORD when Down and a direction go down together. Its
// handler holds the DASH button until a key of the chord is let go. DASH then travels
// like any other button: to the server in the runner's InputState, or straight into
// the local simulation in practice.
class LocalInput {
public:
    explicit LocalInput(engine::EventManager &manager, std::vector<engine::KeyBinding> bindings = KeyBindings());
    ~LocalInput();
    LocalInput(const LocalInput &) = delete;
    LocalInput &operator=(const LocalInput &) = delete;

    // Main thread, once a frame: raises an "input" event for each key that went down
    // or up. `isDown` replaces the keyboard, for tests. Returns how many it raised.
    size_t Poll(engine::ObjectId runner, const std::function<bool(SDL_Scancode)> &isDown = {});
    // After the manager's Handle(): puts the buttons the input and chord events left
    // held on the runner.
    void Apply(engine::GameObject &runner) const;
    uint32_t Buttons() const { return intent.buttons | (dashing ? DASH : 0u); }

private:
    engine::EventManager &manager;
    engine::InputEvents keys;
    engine::ChordEvents chords;
    engine::InputState intent;
    bool dashing = false; // a dash chord fired and none of its keys has been let go
    engine::EventManager::HandlerId handler = 0, chordHandler = 0;
};

// Milestone 4: the race's collisions, deaths and spawns, through the event system. The
// game passes one of these to Step() wherever it simulates - practice and the
// server - and then:
//   - physics reports what each runner ran into, and the course adds the meetings
//     physics cannot see: a runner touching a live hazard, a runner landing on another's
//     head. The engine's CollisionEvents makes each a "collision" event, once per
//     meeting rather than once per frame;
//   - the collision handler decides what a meeting means: a ledge hit from below
//     (side "ceiling") knocks the runner back and opens a potion; landing on a runner
//     (side "floor") is a stomp; touching a hazard raises a "death";
//   - falling into the pit raises a "death" too, through the engine's RespawnEvents;
//   - a death counts, ends the runner's boost and holds it still (Racer::down), and the
//     engine raises a "spawn" respawnSeconds later on the manager's Timeline;
//   - the spawn stands the runner on its checkpoint, briefly protected.
// Events are handled at the end of every physics step (1/120 s), so a collision acts in
// the step it happened, and the death it causes in the next: a chain, one step a link.
// The optional ownership filter restricts which runners the simulation can change.
class RaceEvents {
public:
    RaceEvents(engine::EventManager &manager, engine::World &world, engine::ObjectFilter owns = {},
               double respawnSeconds = RESPAWN_SECONDS);
    ~RaceEvents();
    RaceEvents(const RaceEvents &) = delete;
    RaceEvents &operator=(const RaceEvents &) = delete;

    // Step() and ResolveCourse() call these during each physics step, in this order.
    std::vector<engine::Contact> *Contacts() { return &contacts; } // StepPhysics fills it
    void FindPits(const engine::ObjectFilter &filter);
    void Touch(engine::GameObject &runner, engine::GameObject &other, engine::Contact::Side side);
    void Touch(engine::GameObject &runner, engine::GameObject &hazard); // side from where it is
    void EndStep(); // this step's meetings become collision events; what is due is handled

private:
    void OnCollision(const engine::Event &e);
    void Kill(engine::GameObject &runner, const engine::GameObject &hazard);
    bool Owns(const engine::GameObject &o) const { return !owns || owns(o); }

    engine::EventManager &manager;
    engine::World &world;
    engine::ObjectFilter owns;
    engine::CollisionEvents collisions;
    engine::RespawnEvents respawns; // made before this class registers, so its handlers run first
    std::vector<engine::Contact> contacts;
    std::set<engine::ObjectId> doomed; // a death raised here, not handled yet
    std::vector<engine::EventManager::HandlerId> handlers;
};

} // namespace clockwork
