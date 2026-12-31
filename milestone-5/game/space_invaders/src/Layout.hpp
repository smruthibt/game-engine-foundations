#pragma once

// The one coordinate model. Gameplay, collision and drawing all work in the
// engine's 1920x1080 design space (Engine::GetBaseWidth/GetBaseHeight). The
// only place a screen scale appears is the draw call: systems::Render and the
// HUD multiply by Engine::GetScale(), so what overlaps in the world overlaps
// on screen and no gameplay code knows the window size.

#include "engine/Entity.hpp"   // engine::Vec2

#include <cstdint>

namespace si {

using engine::Vec2;

constexpr float WORLD_W = 1920.0f;
constexpr float WORLD_H = 1080.0f;

// The playfield: the walls the turret and the formation turn at.
constexpr float FIELD_LEFT = 120.0f;
constexpr float FIELD_RIGHT = 1800.0f;
constexpr float FIELD_TOP = 104.0f;      // below the HUD band
constexpr float FIELD_BOTTOM = 1012.0f;  // above the controls legend

// The turret. Its sprite is 15x8 pixels drawn at 5x.
constexpr float PLAYER_W = 75.0f;
constexpr float PLAYER_H = 40.0f;
constexpr float PLAYER_Y = 948.0f;

// An invader whose bottom edge reaches this line has landed: defeat.
constexpr float DEFENSE_LINE_Y = 924.0f;

// Invaders: 12x8 sprites at 5x, laid out on a grid.
constexpr float INVADER_W = 60.0f;
constexpr float INVADER_H = 40.0f;
constexpr float INVADER_SPACING_X = 92.0f;
constexpr float INVADER_SPACING_Y = 62.0f;

// Barriers: four of them, each a grid of independently damageable cells.
constexpr float BARRIER_CELL = 14.0f;
constexpr int BARRIER_COLS = 10;
constexpr int BARRIER_ROWS = 6;
constexpr int BARRIER_COUNT = 4;
constexpr float BARRIER_TOP = 776.0f;
// '#' is a cell, '.' is open. 44 cells per barrier.
extern const char *const BARRIER_SHAPE[BARRIER_ROWS];

// The boss: a 36x16 sprite at 8x.
constexpr float BOSS_W = 288.0f;
constexpr float BOSS_H = 128.0f;
constexpr float BOSS_Y = 148.0f;

enum class EnemyType : uint8_t { Drone, Lancer, Bulwark };
enum class Team : uint8_t { Player, Enemy };
enum class PickupKind : uint8_t { Shield, Rapid, Spread };

const char *EnemyName(EnemyType type);
const char *PickupName(PickupKind kind);

// An axis-aligned box in world units (the same box a Transform holds).
struct Rect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    float Left() const { return x; }
    float Right() const { return x + w; }
    float Top() const { return y; }
    float Bottom() const { return y + h; }
    Vec2 Center() const { return {x + w * 0.5f, y + h * 0.5f}; }
};

} // namespace si
