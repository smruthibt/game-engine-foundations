#pragma once

#include "engine/EventManager.hpp"
#include "engine/Systems.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace engine {

// Raises one "collision" per new contact or trigger entry, not one per frame.
class CollisionEvents {
public:
    explicit CollisionEvents(EventManager &manager) : manager(manager) {}

    size_t Update(const std::vector<Contact> &contacts);
    size_t Update(const std::vector<TriggerEvent> &triggers);
    void Clear() { touching.clear(); }

private:
    EventManager &manager;
    std::set<std::pair<ObjectId, ObjectId>> touching;  // Pairs in contact as of the last update.
};

// Raises "death" on death-zone overlap and schedules "spawn"; acts only on owned objects.
class RespawnEvents {
public:
    RespawnEvents(EventManager &manager, World &world, ObjectFilter owns = {}, double delaySeconds = 0.0);
    ~RespawnEvents();
    RespawnEvents(const RespawnEvents &) = delete;
    RespawnEvents &operator=(const RespawnEvents &) = delete;

    size_t Update(const ObjectFilter &filter = {});
    // Cancels a pending spawn.
    bool CancelRespawn(ObjectId id);
    bool Dying(ObjectId id) const { return dying.count(id) != 0; }
    World &GetWorld() { return world; }

    void SetAutoSpawn(bool on) { autoSpawn = on; }
    // Raises a spawn manually when auto-spawn is off.
    void Spawn(ObjectId id, double delaySeconds = 0.0);

private:
    EventManager &manager;
    World &world;
    ObjectFilter owns;
    double delaySeconds;
    bool autoSpawn = true;
    std::map<ObjectId, uint64_t> pendingSpawns;
    std::map<ObjectId, int> retrySpawns;  // Spawns rejected by queue capacity, retried in Update().
    std::set<ObjectId> dying;  // Death raised, spawn not yet handled.
    EventManager::HandlerId onDeath = 0, onSpawn = 0;
};

// Raises "input" for each bound key change; Apply() updates an InputState.
class InputEvents {
public:
    explicit InputEvents(EventManager &manager, std::vector<KeyBinding> bindings = DefaultKeyBindings());

    // Main thread; `isDown` overrides the keyboard.
    size_t Update(ObjectId target, const std::function<bool(SDL_Scancode)> &isDown = {});

    static void Apply(const Event &input, InputState &state);
    uint32_t Buttons() const { return held; }

private:
    EventManager &manager;
    std::vector<KeyBinding> bindings;
    std::set<SDL_Scancode> down;
    uint32_t held = 0;
};

// Raises "chord" for keys pressed together; optional "press" events are delayed and cancelled by chords.
class ChordEvents {
public:
    explicit ChordEvents(EventManager &manager, double windowSeconds = 0.2);
    ~ChordEvents();
    ChordEvents(const ChordEvents &) = delete;
    ChordEvents &operator=(const ChordEvents &) = delete;

    void Add(const std::string &name, std::vector<SDL_Scancode> keys);
    void SetPresses(bool on) { presses = on; }

    size_t Cancelled() const { return cancelled; }

private:
    struct Chord {
        std::string name;
        std::vector<SDL_Scancode> keys;
        bool fired = false;
    };
    void OnInput(const Event &e);
    bool InAnyChord(SDL_Scancode key) const;

    EventManager &manager;
    double windowSeconds;
    std::vector<Chord> chords;
    std::map<SDL_Scancode, int64_t> downAt;  // Held keys and press times.
    bool presses = false;
    std::map<SDL_Scancode, uint64_t> pendingPress;  // Delayed press sequence numbers.
    size_t cancelled = 0;
    EventManager::HandlerId handler = 0;
};

// Raises "sequence" when keys are pressed in order within a maximum gap.
class SequenceEvents {
public:
    explicit SequenceEvents(EventManager &manager, double maxGapSeconds = 0.3, size_t historySize = 16);
    ~SequenceEvents();
    SequenceEvents(const SequenceEvents &) = delete;
    SequenceEvents &operator=(const SequenceEvents &) = delete;

    // Negative maxGapSeconds uses the default.
    void Add(const std::string &name, std::vector<SDL_Scancode> keys, double maxGapSeconds = -1.0);

private:
    struct Sequence {
        std::string name;
        std::vector<SDL_Scancode> keys;
        double maxGapSeconds;
    };
    struct Press {
        SDL_Scancode key;
        int64_t time;
    };
    void OnInput(const Event &e);

    EventManager &manager;
    double maxGapSeconds;
    size_t historySize;
    std::vector<Sequence> sequences;  // Longest first.
    std::map<ObjectId, std::vector<Press>> history;
    EventManager::HandlerId handler = 0;
};

} // namespace engine
