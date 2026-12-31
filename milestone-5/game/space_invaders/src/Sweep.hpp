#pragma once

// Swept projectile hit detection - a game-side extension of the engine.
//
// Why it is needed: the engine's collision helpers answer "do these boxes
// overlap now?" (Transform::Overlaps, Collision::CheckCollision,
// FindTriggerContacts) and StepPhysics answers overlap with push-out. A shot
// moving 1150 px/s covers 57 px in a capped 0.05 s frame, so an overlap test
// can step clean over a 14 px barrier cell, and push-out would shove the shot
// aside instead of stopping it. So the engine still integrates every shot
// (StepPhysics, with no Solid colliders in the world, is pure integration),
// and this module tests the whole path the shot travelled that frame against
// every target, and reports the EARLIEST valid impact. That one result is what
// makes barriers in front of a target absorb the shot first, what stops a shot
// at its first impact, and what keeps the answer the same at any frame rate.

#include "Layout.hpp"

#include "engine/GameObject.hpp"   // ObjectId

#include <functional>
#include <optional>
#include <vector>

namespace si {

enum class TargetKind : uint8_t { Barrier, Invader, Boss, Player };

// Which targets each team's shots can hit: player shots hit barriers, invaders
// and the boss; enemy shots hit barriers and the player. Never their own side.
bool TeamCanHit(Team team, TargetKind kind);

struct Target {
    engine::ObjectId id = engine::NO_OBJECT;
    TargetKind kind = TargetKind::Barrier;
    Rect box;
};

struct Hit {
    size_t index = 0;   // into the target list
    float t = 0.0f;     // 0 at `from`, 1 at `to`
};

// A box of half extents `half` whose centre moves from `from` to `to` against
// a still `target`. On a hit, `tHit` is the fraction of the path at first
// contact (0 if it started inside). Touching edges do not count, matching
// Transform::Overlaps.
bool SweepBox(Vec2 from, Vec2 to, Vec2 half, const Rect &target, float &tHit);

// The earliest target along the path that the team may hit and that `alive`
// accepts. Equal times go to barriers first (they are in front), then to the
// lower id, so the result never depends on list order.
std::optional<Hit> EarliestHit(Vec2 from, Vec2 to, Vec2 half, Team team, const std::vector<Target> &targets,
                               const std::function<bool(const Target &)> &alive = {});

// The box covering both: a moving target's hitbox for one frame, so a dash
// can never carry the turret over a shot between two frames.
Rect Union(const Rect &a, const Rect &b);

} // namespace si
