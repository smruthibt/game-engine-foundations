#pragma once

// The game's own components. Each is declared with ENGINE_COMPONENT, which
// routes its new/delete through engine::TypePool<T>, so once
// ReserveComponentPools() has run, every one of these lives in a reserved
// pool (Memory.hpp). They hold data only; the rules that read them are in
// Game.cpp. None of them travels over a network, so none writes itself.

#include "Layout.hpp"
#include "SpawnBudget.hpp"

#include "engine/GameObject.hpp"

#include <SDL3/SDL.h>

namespace si {

struct Invader : engine::Component {
    ENGINE_COMPONENT(Invader)
    EnemyType type = EnemyType::Drone;
    int hp = 1;
    int maxHp = 1;
    int points = 10;
    int row = 0;
    int column = 0;
    float flash = 0.0f;    // seconds of white hit flash left
    float charge = -1.0f;  // >= 0 while it glows before firing
    bool dead = false;     // set once, the moment it dies: score, drop and death happen once
};

struct Projectile : engine::Component {
    ENGINE_COMPONENT(Projectile)
    Team team = Team::Player;
    int damage = 1;
    Vec2 prevCenter;          // where its centre was before this frame's move
    bool spent = false;       // it has hit something: never hits again
    bool formation = false;   // fired by the formation (counts toward the wave's limit)
};

struct BarrierCell : engine::Component {
    ENGINE_COMPONENT(BarrierCell)
    int hp = 2;
    int maxHp = 2;
    int barrier = 0;
};

struct Pickup : engine::Component {
    ENGINE_COMPONENT(Pickup)
    PickupKind kind = PickupKind::Shield;
    bool collected = false;
};

struct Effect : engine::Component {
    ENGINE_COMPONENT(Effect)
    float age = 0.0f;
    float life = 0.3f;
    Uint8 alpha = 255;
    float grow = 0.0f;   // px per second the box grows (negative shrinks)
};

struct PlayerShip : engine::Component {
    ENGINE_COMPONENT(PlayerShip)
};

struct BossPart : engine::Component {
    ENGINE_COMPONENT(BossPart)
    bool shield = false;
};

// Reserves every component pool the game uses, sized from the pool plan so
// that no component can ever overflow to the heap (each object holds at most
// one of each type). TypePools are process-wide; this re-reserves only when a
// pool is too small and none of its objects is alive. Returns false if some
// pool could not be reserved (objects alive), in which case that type keeps
// its old pool and overflows to new.
bool ReserveComponentPools(const Capacities &caps);

} // namespace si
