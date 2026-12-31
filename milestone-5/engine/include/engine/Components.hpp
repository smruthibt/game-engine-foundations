#pragma once

#include "engine/Entity.hpp"
#include "engine/GameObject.hpp"
#include "engine/Serialize.hpp"

#include <SDL3/SDL.h>

#include <cmath>
#include <string>

namespace engine {

// Position and box size in world units.
struct Transform : Component {
    ENGINE_COMPONENT(Transform)
    Vec2 position;
    Vec2 size = {32.0f, 32.0f};

    Transform() = default;
    Transform(float x, float y, float w, float h) : position{x, y}, size{w, h} {}

    float Left() const { return position.x; }
    float Right() const { return position.x + size.x; }
    float Top() const { return position.y; }
    float Bottom() const { return position.y + size.y; }
    Vec2 Center() const { return {position.x + size.x * 0.5f, position.y + size.y * 0.5f}; }

    // Strict overlap: touching edges do not count.
    bool Overlaps(const Transform &o) const {
        return Left() < o.Right() && o.Left() < Right() && Top() < o.Bottom() && o.Top() < Bottom();
    }

    void Write(Writer &w) const override { w.F32(position.x); w.F32(position.y); w.F32(size.x); w.F32(size.y); }
    void Read(Reader &r) override { position.x = r.F32(); position.y = r.F32(); size.x = r.F32(); size.y = r.F32(); }
};

// A body moved by the physics system.
struct RigidBody : Component {
    ENGINE_COMPONENT(RigidBody)
    Vec2 velocity;
    bool gravity = false;

    bool grounded = false;
    ObjectId ground = NO_OBJECT;  // Runtime only: object currently stood on.
    Vec2 groundLast;  // Runtime only: last ground position, used to carry riders.

    void Write(Writer &w) const override { w.F32(velocity.x); w.F32(velocity.y); w.Bool(gravity); w.Bool(grounded); }
    void Read(Reader &r) override { velocity.x = r.F32(); velocity.y = r.F32(); gravity = r.Bool(); grounded = r.Bool(); }
};

// Solid blocks movers (optionally one-way from above); Trigger only reports overlap.
struct Collider : Component {
    ENGINE_COMPONENT(Collider)
    enum class Type : uint8_t { Solid, Trigger };
    Type type = Type::Solid;
    bool oneWay = false;

    Collider() = default;
    explicit Collider(Type t, bool oneWayLedge = false) : type(t), oneWay(oneWayLedge) {}

    void Write(Writer &w) const override { w.U8(static_cast<uint8_t>(type)); w.Bool(oneWay); }
    void Read(Reader &r) override { type = r.U8() == 1 ? Type::Trigger : Type::Solid; oneWay = r.Bool(); }
};

// Draw data; objects without one, or not visible, are hidden.
struct Renderable : Component {
    ENGINE_COMPONENT(Renderable)
    SDL_Color color = {255, 255, 255, 255};
    bool visible = true;
    bool flipX = false;  // Mirror horizontally.
    int layer = 0;  // Lower layers draw first.
    std::string sprite;  // Image under media/; empty draws a flat rectangle.
    int frames = 1;
    int frameWidth = 0;
    int frameHeight = 0;
    int frameMs = 100;

    Renderable() = default;
    explicit Renderable(SDL_Color c, int drawLayer = 0) : color(c), layer(drawLayer) {}

    void Write(Writer &w) const override {
        w.U8(color.r); w.U8(color.g); w.U8(color.b); w.U8(color.a);
        w.Bool(visible); w.Bool(flipX); w.I32(layer); w.Str(sprite);
        w.U16(static_cast<uint16_t>(frames)); w.U16(static_cast<uint16_t>(frameWidth));
        w.U16(static_cast<uint16_t>(frameHeight)); w.U16(static_cast<uint16_t>(frameMs));
    }
    void Read(Reader &r) override {
        color.r = r.U8(); color.g = r.U8(); color.b = r.U8(); color.a = r.U8();
        visible = r.Bool(); flipX = r.Bool(); layer = r.I32(); sprite = r.Str();
        frames = r.U16(); frameWidth = r.U16(); frameHeight = r.U16(); frameMs = r.U16();
    }
};

// Buttons held by a player, as a bit set.
struct InputState : Component {
    ENGINE_COMPONENT(InputState)
    enum Button : uint32_t { Left = 1u, Right = 2u, Up = 4u, Down = 8u, Jump = 16u, Action = 32u };
    uint32_t buttons = 0;

    bool Held(Button b) const { return (buttons & b) != 0; }
    void Set(Button b, bool down) { buttons = down ? (buttons | b) : (buttons & ~static_cast<uint32_t>(b)); }

    void Write(Writer &w) const override { w.U32(buttons); }
    void Read(Reader &r) override { buttons = r.U32(); }
};

// Converts InputState into run and jump motion.
struct PlatformerController : Component {
    ENGINE_COMPONENT(PlatformerController)
    float moveSpeed = 320.0f;
    float jumpSpeed = 760.0f;
    int facing = 1;
    bool flipSprite = true;

    bool jumpLatched = false;  // Runtime only: Jump was held last step.

    void Write(Writer &w) const override { w.F32(moveSpeed); w.F32(jumpSpeed); w.I32(facing); w.Bool(flipSprite); }
    void Read(Reader &r) override { moveSpeed = r.F32(); jumpSpeed = r.F32(); facing = r.I32(); flipSprite = r.Bool(); }
};

// Moves along a linear or circular path as a pure function of time.
struct PathMover : Component {
    ENGINE_COMPONENT(PathMover)
    enum class Pattern : uint8_t { Linear, Circular };
    Pattern pattern = Pattern::Linear;
    Vec2 origin;
    Vec2 offset;
    float radius = 0.0f;
    float period = 4.0f;
    float phase = 0.0f;

    static constexpr float TWO_PI = 6.28318530718f;

    Vec2 PositionAt(double seconds) const {
        const double cycles = (period > 0.0f ? seconds / period : 0.0) + phase;
        const double angle = TWO_PI * (cycles - std::floor(cycles));
        if (pattern == Pattern::Circular) {
            return {origin.x + radius * static_cast<float>(std::cos(angle)),
                    origin.y + radius * static_cast<float>(std::sin(angle))};
        }
        const float s = 0.5f - 0.5f * static_cast<float>(std::cos(angle));
        // Eased 0 -> 1 -> 0 over one period.
        return {origin.x + offset.x * s, origin.y + offset.y * s};
    }

    void Write(Writer &w) const override {
        w.U8(static_cast<uint8_t>(pattern));
        w.F32(origin.x); w.F32(origin.y); w.F32(offset.x); w.F32(offset.y);
        w.F32(radius); w.F32(period); w.F32(phase);
    }
    void Read(Reader &r) override {
        pattern = r.U8() == 1 ? Pattern::Circular : Pattern::Linear;
        origin.x = r.F32(); origin.y = r.F32(); offset.x = r.F32(); offset.y = r.F32();
        radius = r.F32(); period = r.F32(); phase = r.F32();
    }
};

// Hidden marker where players (re)appear.
struct SpawnPoint : Component {
    ENGINE_COMPONENT(SpawnPoint)
    int index = 0;

    SpawnPoint() = default;
    explicit SpawnPoint(int i) : index(i) {}

    void Write(Writer &w) const override { w.I32(index); }
    void Read(Reader &r) override { index = r.I32(); }
};

// Hidden area that sends Respawn objects back to a spawn point.
struct DeathZone : Component {
    ENGINE_COMPONENT(DeathZone)
};

// Marks an object affected by death zones and its target spawn index.
struct Respawn : Component {
    ENGINE_COMPONENT(Respawn)
    int spawnIndex = 0;
    int deaths = 0;

    void Write(Writer &w) const override { w.I32(spawnIndex); w.I32(deaths); }
    void Read(Reader &r) override { spawnIndex = r.I32(); deaths = r.I32(); }
};

// Local view: top-left world position and visible extent.
struct Camera : Component {
    Vec2 position;
    Vec2 view = {1920.0f, 1080.0f};
    ObjectId target = NO_OBJECT;
    // Camera is clamped to these bounds when max > min.
    Vec2 boundsMin;
    Vec2 boundsMax;
};

// Hidden edge box that scrolls its camera when the target pushes into it.
struct ScrollBoundary : Component {
    enum class Side : uint8_t { Left, Right, Top, Bottom };
    Side side = Side::Right;
    float inset = 400.0f;
    float thickness = 40.0f;
    ObjectId camera = NO_OBJECT;

    ScrollBoundary() = default;
    ScrollBoundary(ObjectId cam, Side s, float in) : side(s), inset(in), camera(cam) {}
};

// Marks a networked object; owner -1 is the server, otherwise a client or peer id.
struct NetIdentity : Component {
    ENGINE_COMPONENT(NetIdentity)
    int owner = -1;
    int64_t stampMicros = 0;  // Owner's steady-clock sample time, used for latency.

    NetIdentity() = default;
    explicit NetIdentity(int ownerId) : owner(ownerId) {}

    void Write(Writer &w) const override { w.I32(owner); w.I64(stampMicros); }
    void Read(Reader &r) override { owner = r.I32(); stampMicros = r.I64(); }
};

} // namespace engine
