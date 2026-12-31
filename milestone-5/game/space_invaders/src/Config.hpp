#pragma once

// Every tunable in one place: enemy types, the three formation waves and the
// boss wave, the turret, the dash, timings and the pool plan. Tests make
// their own Config to build small deterministic scenarios.

#include "Boss.hpp"
#include "Layout.hpp"
#include "SpawnBudget.hpp"
#include "Upgrades.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>

namespace si {

struct EnemyStats {
    int hp;
    int points;
    float shotSpeedFactor;   // times the wave's enemy shot speed
    int pickWeight;          // how likely this type is picked to fire, when exposed
    bool aims;               // fires slightly toward the turret (only from the formation's lowest row)
};
EnemyStats StatsOf(EnemyType type);

struct WaveSpec {
    const char *name;
    const char *subtitle;
    bool boss;
    int rows, cols;
    std::array<EnemyType, 6> rowTypes;   // top to bottom
    float top;                           // the formation's top edge at the start
    float baseSpeed, maxSpeed;           // marching speed, px/s
    float descend;                       // px per wall
    float fireInterval;                  // seconds between formation shots (+-20%)
    int maxShots;                        // formation shots in flight at once
    float shotSpeed;
    float pickupChance;                  // per kill, when the drop gate allows
};

constexpr int WAVE_COUNT = 4;   // three formations, then the boss
const WaveSpec &Wave(int index);

struct Config {
    uint32_t seed = 581;
    float maxStep = 0.05f;   // the engine also caps dt here (Engine::Run)
    int startLives = 3;

    // Keys. Each already has its own action; the double taps reuse them.
    SDL_Scancode keyLeft = SDL_SCANCODE_LEFT;
    SDL_Scancode keyRight = SDL_SCANCODE_RIGHT;
    SDL_Scancode keyFire = SDL_SCANCODE_SPACE;

    // Turret and weapon.
    float playerSpeed = 480.0f;
    float fireInterval = 0.30f;
    float rapidInterval = 0.13f;
    float spreadIntervalFactor = 1.3f;
    float shotSpeed = 1150.0f;
    float shotW = 6.0f, shotH = 22.0f;
    float spreadAngleDeg = 9.0f;

    // Damage and protection.
    float downTime = 1.0f;            // turret wrecked, waiting to respawn
    float respawnProtection = 2.0f;   // blinking, cannot lose a life
    float shieldProtection = 1.0f;    // after a shield charge absorbs a hit

    // Dash (double-tap Left or Right).
    double doubleTapGap = 0.25;   // seconds between the two key-downs, on the event timeline
    float dashDistance = 280.0f;
    float dashDuration = 0.14f;
    float dashCooldown = 1.1f;
    float dashMinTravel = 12.0f;  // closer to the wall than this: rejected, nothing consumed

    // Strafe shot (a chord: Left+Space or Right+Space pressed together).
    double chordWindow = 0.12;    // the keys' presses must land this close together, on the event timeline;
                                  // it is also how long every Space press waits before it fires (the chord may still claim it)
    float strafeCooldown = 0.9f;
    float strafeAnglesDeg[3] = {16.0f, 26.0f, 36.0f};   // from straight up, leaning the way the turret moves
    float tapBuffer = 0.4f;       // a Space press fires within this long, even if the key was already let go

    // Flow.
    float introTime = 2.2f;
    float clearTime = 1.8f;
    float bossDeathTime = 2.0f;
    float chargeTime = 0.35f;     // an invader glows this long before it fires
    float enemyShotW = 9.0f, enemyShotH = 24.0f;
    float orbSize = 18.0f;
    float pickupFallSpeed = 150.0f;
    int bossPoints = 1000;

    UpgradeRules upgrades;
    DropRules drops;
    BossTuning boss;

    // Pools: each category's share of the World's GameObject pool.
    Capacities capacities = Capacities::Default();
    // 0: reserve exactly capacities.Total(). Tests set it lower to force
    // TryCreate() failures the budget cannot see.
    size_t worldCapacityOverride = 0;

    // Test switches; the game always runs with both on.
    bool enemyFire = true;
    bool formationMoves = true;
    float pickupChanceOverride = -1.0f;   // >= 0 replaces every wave's drop chance

    // Seconds per tic for the event timeline when the clock cannot say
    // (a Timeline anchored to a counter, in tests). Real time: unused.
    double fallbackSecondsPerTic = 1e-6;
};

} // namespace si
