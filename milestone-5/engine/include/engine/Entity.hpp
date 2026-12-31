#pragma once

#include <SDL3/SDL.h>

#include "engine/Timeline.hpp"

namespace engine {

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

// Lightweight drawable box with position, velocity and optional sprite animation.
class Entity {
public:
    Vec2 position;
    Vec2 velocity;
    Vec2 size = {32.0f, 32.0f};

    bool affectedByGravity = false;
    bool active = true;

    // Fill color without a texture, tint with one.
    SDL_Color color = {255, 255, 255, 255};

    SDL_Texture *texture = nullptr;
    int frameCount = 1;
    int currentFrame = 0;
    int frameWidth = 0;
    int frameHeight = 0;
    Uint32 frameDelayMs = 100;

    // Animation start time on its timeline; negative until first update.
    double animationStartSeconds = -1.0;

    // World-space bounds, independent of render scale.
    SDL_FRect GetBounds() const;

    void SetTexture(SDL_Texture *tex, int frameCount, int frameWidth, int frameHeight, Uint32 frameDelayMs = 100);
    // Advances the sprite frame based on the given timeline.
    void UpdateAnimation(const Timeline &clock);

    // Draws at the given scale relative to the camera's top-left world point.
    void Draw(SDL_Renderer *renderer, float scale = 1.0f, Vec2 camera = {}) const;
};

} // namespace engine
