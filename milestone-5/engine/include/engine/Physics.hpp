#pragma once

#include "engine/Entity.hpp"

namespace engine {

// Simple Entity integrator with a shared gravity value.
class Physics {
public:
    static void SetGravity(float gravityPixelsPerSecondSquared);
    static float GetGravity();

    static void Update(Entity &entity, float deltaSeconds);

private:
    static float gravity;
};

} // namespace engine
