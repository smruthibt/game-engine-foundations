#pragma once

// Bubble Shooter's own components. Each is declared with the engine's
// ENGINE_COMPONENT macro, which routes its operator new/delete through
// engine::TypePool<T>, so once BubbleGame calls engine::ReservePool<T>(n)
// every one of these is made in that pool (Memory.hpp, GameObject.hpp).
//
// None of them travels over a network (the game is single-player), so their
// Write/Read are the engine's empty defaults.

#include "engine/Components.hpp"

#include <cstdint>

namespace bubble {

enum class BubbleKind : uint8_t {
    Normal,    // a colour; matches in groups of MATCH_SIZE
    Armored,   // colourless steel with ARMOR_HP armor; never matches
    Bomb,      // colourless; explodes when activated
};

// A cell of the hex grid. Rows count down from the ceiling.
struct Cell {
    int row = -1;
    int col = -1;
    bool operator==(const Cell &o) const { return row == o.row && col == o.col; }
    bool operator!=(const Cell &o) const { return !(*this == o); }
    bool operator<(const Cell &o) const { return row != o.row ? row < o.row : col < o.col; }
    bool Valid() const { return row >= 0 && col >= 0; }
};

// An attached bubble: what it is and where it sits. The board's grid index
// (Board) maps a cell to the object's id; this is the reverse link.
struct Bubble : engine::Component {
    ENGINE_COMPONENT(Bubble)
    BubbleKind kind = BubbleKind::Normal;
    int color = 0;      // 0..COLOR_COUNT-1 for Normal bubbles
    int armor = 0;      // Armored only
    Cell cell;

    Bubble() = default;
    Bubble(BubbleKind k, int c, int a, Cell at) : kind(k), color(c), armor(a), cell(at) {}
};

// What the launcher holds or has fired: a colour, or (only when the board has
// no coloured bubbles left) a bomb shot.
struct ShotType {
    bool bomb = false;
    int color = 0;
    static ShotType Color(int c) { return ShotType{false, c}; }
    static ShotType Bomb() { return ShotType{true, 0}; }
    bool operator==(const ShotType &o) const { return bomb == o.bomb && (bomb || color == o.color); }
};

// The shot in flight. Its centre is the object's Transform centre; motion is
// the game's swept-circle step (ShotPhysics), not the engine's AABB physics.
struct Projectile : engine::Component {
    ENGINE_COMPONENT(Projectile)
    ShotType type;
    engine::Vec2 center;
    engine::Vec2 direction;   // unit length
    float speed = 0.0f;
    int bounces = 0;
    float traveled = 0.0f;

    Projectile() = default;
    Projectile(ShotType t, engine::Vec2 c, engine::Vec2 d, float s) : type(t), center(c), direction(d), speed(s) {}
};

// The launcher's aim. Its InputState (an engine component) holds the buttons
// the input events say are down.
struct Launcher : engine::Component {
    ENGINE_COMPONENT(Launcher)
    float angle = 0.0f;       // radians from straight up; negative aims left
    float holdSeconds = 0.0f; // how long one direction has been held (aim ramp)
    int holdDirection = 0;
};

// A transient visual effect in the effects World. It never takes part in the
// board's occupancy, matching or the defeat check.
struct Fx : engine::Component {
    ENGINE_COMPONENT(Fx)
    enum class Type : uint8_t { Ring, Shard, Drop, Flash };
    Type type = Type::Ring;
    float age = 0.0f;
    float life = 0.5f;
    float startSize = 0.0f;
    float endSize = 0.0f;
    uint8_t alpha = 255;

    Fx() = default;
    Fx(Type t, float l, float s0, float s1, uint8_t a = 255) : type(t), life(l), startSize(s0), endSize(s1), alpha(a) {}
};

} // namespace bubble
