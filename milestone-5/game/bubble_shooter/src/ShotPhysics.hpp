#pragma once

// How a shot moves: a circle swept along a straight line, reflecting off the
// side walls, stopping at the first bubble or the ceiling it touches.
//
// Why not the engine's physics: StepPhysics and Collision work on
// axis-aligned boxes and respond by pushing out and zeroing velocity. A
// bubble shot needs circle-circle contact, mirror reflection off the walls
// and an exact first-contact point to snap to the hex grid, so this is the
// game-side extension the engine leaves to games ("what happens after - stop,
// bounce, die - is yours").
//
// The sweep is analytic, not stepped: each leg solves for the earliest wall,
// ceiling or bubble contact along the ray, so a shot of any speed and any
// frame time cannot pass through a bubble (no tunnelling). The projectile
// calls it every frame with the distance it travels that frame; the aiming
// guide calls the very same function with its own length and bounce limit,
// so what the guide shows is what the shot does.

#include "Board.hpp"

#include <vector>

namespace bubble {

struct SweepResult {
    enum class Stop {
        Distance,     // went the whole distance without touching anything
        Bubble,       // touched the bubble at `cell`
        Ceiling,      // reached the ceiling
        BounceLimit,  // was about to reflect more times than allowed
    };
    Stop stop = Stop::Distance;
    engine::Vec2 position;    // centre where it stopped
    engine::Vec2 direction;   // after any reflections
    float traveled = 0.0f;
    int bounces = 0;          // wall reflections during this sweep
    Cell cell;                // the touched bubble, for Stop::Bubble
};

struct SweepLimits {
    float distance = 0.0f;
    int maxBounces = 1 << 20;   // the projectile: as many as it needs
    float contactDistance = CONTACT_DISTANCE;
};

// Sweeps a circle of the layout's radius from `start` along unit `direction`.
// `path`, when given, receives the start, every reflection point and the end.
SweepResult Sweep(const Board &board, const Layout &layout, engine::Vec2 start, engine::Vec2 direction,
                  const SweepLimits &limits, std::vector<engine::Vec2> *path = nullptr);

// The direction for an aim angle (radians from straight up, negative = left).
engine::Vec2 AimDirection(float angle);

} // namespace bubble
