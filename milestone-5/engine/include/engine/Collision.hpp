#pragma once

#include "engine/Entity.hpp"

namespace engine {

// Axis-aligned bounding-box tests between entities.
class Collision {
public:
    static bool CheckCollision(const Entity &a, const Entity &b);

    // Minimum push-out along the shallower axis, or (0,0) if not overlapping.
    static Vec2 Resolve(const Entity &mover, const Entity &solid);
};

} // namespace engine
