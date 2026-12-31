#pragma once

// Colours and sprite names shared by the simulation (which sets each
// object's Renderable) and the view (HUD, overlays, legend). Team colours:
// everything of the player's is cool cyan/white; everything hostile is warm
// red/orange/magenta, so a shot's team reads at a glance.

#include "Layout.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

namespace si {

namespace sprite {
constexpr const char *DRONE = "drone";
constexpr const char *LANCER = "lancer";
constexpr const char *BULWARK = "bulwark";
constexpr const char *PLAYER = "player";
constexpr const char *RING = "ring";
constexpr const char *BOSS = "boss";
constexpr const char *BOSS_SHIELD = "boss_shield";
constexpr const char *ENEMY_SHOT = "enemy_shot";
constexpr const char *ORB = "orb";
constexpr const char *PICKUP_SHIELD = "pickup_shield";
constexpr const char *PICKUP_RAPID = "pickup_rapid";
constexpr const char *PICKUP_SPREAD = "pickup_spread";
} // namespace sprite

namespace palette {
constexpr SDL_Color WHITE = {255, 255, 255, 255};
constexpr SDL_Color PLAYER = {90, 225, 255, 255};
constexpr SDL_Color PLAYER_SHOT = {170, 250, 255, 255};
constexpr SDL_Color STRAFE_SHOT = {190, 255, 215, 255};   // still the player's cool family, a greener white
constexpr SDL_Color ENEMY_SHOT = {255, 70, 120, 255};
constexpr SDL_Color RAIN = {255, 70, 60, 255};
constexpr SDL_Color BOSS_ORB = {255, 150, 50, 255};
constexpr SDL_Color DRONE = {110, 235, 130, 255};
constexpr SDL_Color LANCER = {255, 165, 60, 255};
constexpr SDL_Color BULWARK = {175, 135, 255, 255};
constexpr SDL_Color BARRIER = {80, 215, 120, 255};
constexpr SDL_Color BARRIER_HURT = {150, 150, 70, 255};
constexpr SDL_Color SHIELD = {120, 220, 255, 255};
constexpr SDL_Color RAPID = {255, 215, 80, 255};
constexpr SDL_Color SPREAD = {255, 120, 220, 255};
constexpr SDL_Color BOSS = {205, 210, 235, 255};
constexpr SDL_Color BOSS_ENRAGED = {255, 170, 150, 255};
constexpr SDL_Color BOSS_EXPOSED = {255, 80, 80, 255};
constexpr SDL_Color DANGER = {255, 60, 60, 255};
constexpr SDL_Color SAFE = {90, 255, 140, 255};
constexpr SDL_Color HUD = {225, 230, 245, 255};
constexpr SDL_Color HUD_DIM = {140, 150, 175, 255};

inline SDL_Color Mix(SDL_Color a, SDL_Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto lerp = [t](Uint8 x, Uint8 y) { return static_cast<Uint8>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t); };
    return {lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
}

inline SDL_Color WithAlpha(SDL_Color c, Uint8 a) { return {c.r, c.g, c.b, a}; }

inline SDL_Color TypeColor(EnemyType t) {
    switch (t) {
    case EnemyType::Drone: return DRONE;
    case EnemyType::Lancer: return LANCER;
    case EnemyType::Bulwark: return BULWARK;
    }
    return DRONE;
}

inline SDL_Color PickupColor(PickupKind k) {
    switch (k) {
    case PickupKind::Shield: return SHIELD;
    case PickupKind::Rapid: return RAPID;
    case PickupKind::Spread: return SPREAD;
    }
    return SHIELD;
}

inline const char *TypeSprite(EnemyType t) {
    switch (t) {
    case EnemyType::Drone: return sprite::DRONE;
    case EnemyType::Lancer: return sprite::LANCER;
    case EnemyType::Bulwark: return sprite::BULWARK;
    }
    return sprite::DRONE;
}

inline const char *PickupSprite(PickupKind k) {
    switch (k) {
    case PickupKind::Shield: return sprite::PICKUP_SHIELD;
    case PickupKind::Rapid: return sprite::PICKUP_RAPID;
    case PickupKind::Spread: return sprite::PICKUP_SPREAD;
    }
    return sprite::PICKUP_SHIELD;
}
} // namespace palette

} // namespace si
