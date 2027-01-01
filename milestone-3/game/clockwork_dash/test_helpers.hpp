#pragma once

// Helpers shared by the three test programs.

#include "Game.hpp"

#include <cstdio>

inline int failures = 0;

inline void Check(bool ok, const char *name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

inline int Players(engine::World &w) {
    int count = 0;
    w.Each<clockwork::Racer>([&](engine::GameObject &, clockwork::Racer &) { ++count; });
    return count;
}

// Puts a runner at rest at (x, y); the default y stands it on the floor.
inline void MoveTo(engine::GameObject &p, float x, float y = clockwork::FLOOR_Y - clockwork::RUNNER_HEIGHT) {
    p.Get<engine::Transform>()->position = {x, y};
    auto &body = *p.Get<engine::RigidBody>();
    body.velocity = {0, 0};
    body.ground = engine::NO_OBJECT;
}
