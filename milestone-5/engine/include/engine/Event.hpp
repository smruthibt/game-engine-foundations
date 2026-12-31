#pragma once

#include "engine/Entity.hpp"
#include "engine/GameObject.hpp"
#include "engine/Serialize.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace engine {

// Event types raised by the engine.
namespace events {
constexpr const char *COLLISION = "collision";  // a, b, side, trigger
constexpr const char *DEATH = "death";  // object, zone, cause
constexpr const char *SPAWN = "spawn";  // object, spawn
constexpr const char *INPUT = "input";  // object, key, button, down, buttons
constexpr const char *CHORD = "chord";  // object, name
constexpr const char *SEQUENCE = "sequence";  // object, name
constexpr const char *PRESS = "press";  // object, key, button

constexpr const char *REPLAY_RECORD_START = "replay_record_start";
constexpr const char *REPLAY_RECORD_STOP = "replay_record_stop";
constexpr const char *REPLAY_PLAY = "replay_play";  // seconds, speed
constexpr const char *REPLAY_PAUSE = "replay_pause";
constexpr const char *REPLAY_RESUME = "replay_resume";
constexpr const char *REPLAY_SPEED = "replay_speed";  // speed
constexpr const char *REPLAY_STOP = "replay_stop";
constexpr const char *REPLAY_FINISHED = "replay_finished";
} // namespace events

// Lower values are handled first among events due together.
enum EventPriority : int { PRIORITY_HIGH = 0, PRIORITY_NORMAL = 1, PRIORITY_LOW = 2 };

// Source id for events raised locally or by the server.
constexpr int SOURCE_LOCAL = -1;

// Event type name, hashed once for fast comparison.
class EventType {
public:
    EventType() = default;
    EventType(const char *name);  // Implicit so string literals can be used as types.
    EventType(std::string name);

    uint32_t Id() const { return id; }
    const std::string &Name() const { return name; }
    bool operator==(const EventType &other) const { return id == other.id; }
    bool operator!=(const EventType &other) const { return id != other.id; }

    // FNV-1a, stable across processes.
    static uint32_t Hash(const std::string &name);

private:
    uint32_t id = 0;
    std::string name;
};

// Tags a parameter as a game object reference.
struct ObjectRef {
    ObjectId id = NO_OBJECT;
};

// Tagged event parameter value.
class Value {
public:
    enum class Kind : uint8_t { Bool, Int, Float, Text, Object, Point };

    Value() = default;
    explicit Value(bool v) : data(v) {}
    explicit Value(int64_t v) : data(v) {}
    explicit Value(float v) : data(v) {}
    explicit Value(std::string v) : data(std::move(v)) {}
    explicit Value(ObjectRef v) : data(v) {}
    explicit Value(Vec2 v) : data(v) {}

    Kind GetKind() const { return static_cast<Kind>(data.index()); }

    void Write(Writer &w) const;
    static Value Read(Reader &r);

    // Accessors return `fallback` for a different kind.
    bool AsBool(bool fallback = false) const;
    int64_t AsInt(int64_t fallback = 0) const;
    float AsFloat(float fallback = 0.0f) const;
    std::string AsText(const std::string &fallback = {}) const;
    ObjectId AsObject(ObjectId fallback = NO_OBJECT) const;
    Vec2 AsPoint(Vec2 fallback = {}) const;

    std::string Describe() const;

private:
    std::variant<bool, int64_t, float, std::string, ObjectRef, Vec2> data{false};
};

// Typed event with named parameters; can be queued, delayed, recorded and sent.
class Event {
public:
    Event() = default;
    explicit Event(EventType type, int priority = PRIORITY_NORMAL) : type(std::move(type)), priority(priority) {}

    const EventType &Type() const { return type; }
    bool Is(const EventType &t) const { return type == t; }

    // Chainable parameter setters.
    Event &Bool(const std::string &name, bool v);
    Event &Int(const std::string &name, int64_t v);
    Event &Float(const std::string &name, float v);
    Event &Text(const std::string &name, std::string v);
    Event &Object(const std::string &name, ObjectId v);
    Event &Point(const std::string &name, Vec2 v);

    bool Has(const std::string &name) const { return params.count(name) != 0; }
    bool GetBool(const std::string &name, bool fallback = false) const;
    int64_t GetInt(const std::string &name, int64_t fallback = 0) const;
    float GetFloat(const std::string &name, float fallback = 0.0f) const;
    std::string GetText(const std::string &name, const std::string &fallback = {}) const;
    ObjectId GetObject(const std::string &name, ObjectId fallback = NO_OBJECT) const;
    Vec2 GetPoint(const std::string &name, Vec2 fallback = {}) const;
    const std::map<std::string, Value> &Params() const { return params; }

    // Fields stamped by the EventManager when raised.
    int priority = PRIORITY_NORMAL;
    int64_t time = 0;  // Due time in manager tics.
    int age = 0;  // Handling depth: 0 if raised outside a handler.
    uint64_t sequence = 0;  // Raise order; final tie-breaker.
    int source = SOURCE_LOCAL;
    bool remote = false;  // Arrived over the network.
    int64_t originTime = 0;  // Time on the raising endpoint.
    float delay = 0.0f;  // Requested delay in seconds; travels with the event.

    // One-line description for logs.
    std::string Describe() const;

    // Receivers keep the sender's time as originTime.
    void Write(Writer &w) const;
    bool Read(Reader &r);

private:
    EventType type;
    std::map<std::string, Value> params;
};

// Batched network message; prefixed with 'E' to distinguish it from snapshots.
std::string EncodeEvents(const std::vector<Event> &batch, Encoding encoding);
bool DecodeEvents(const std::string &message, std::vector<Event> &out);
bool IsEventMessage(const std::string &message);

} // namespace engine
