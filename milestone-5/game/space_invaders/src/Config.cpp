#include "Config.hpp"

namespace si {

const char *const BARRIER_SHAPE[BARRIER_ROWS] = {
    "..######..",
    ".########.",
    "##########",
    "##########",
    "###....###",
    "##......##",
};

const char *EnemyName(EnemyType type) {
    switch (type) {
    case EnemyType::Drone: return "Drone";
    case EnemyType::Lancer: return "Lancer";
    case EnemyType::Bulwark: return "Bulwark";
    }
    return "?";
}

const char *PickupName(PickupKind kind) {
    switch (kind) {
    case PickupKind::Shield: return "SHIELD";
    case PickupKind::Rapid: return "RAPID";
    case PickupKind::Spread: return "SPREAD";
    }
    return "?";
}

EnemyStats StatsOf(EnemyType type) {
    switch (type) {
    case EnemyType::Drone: return {1, 10, 1.0f, 1, false};     // standard
    case EnemyType::Lancer: return {1, 20, 1.25f, 3, true};    // shooter: fires more, faster, aimed
    case EnemyType::Bulwark: return {3, 30, 1.0f, 1, false};   // armored: three hits
    }
    return {1, 10, 1.0f, 1, false};
}

namespace {
using E = EnemyType;
const WaveSpec WAVES[WAVE_COUNT] = {
    {"WAVE 1  SCOUT SWARM", "drones and a line of bulwarks", false, 4, 10,
     {E::Bulwark, E::Drone, E::Drone, E::Drone, E::Drone, E::Drone}, 170.0f,
     42.0f, 260.0f, 26.0f, 1.25f, 2, 300.0f, 0.08f},
    {"WAVE 2  LANCER PATROL", "lancers fire faster, aimed shots", false, 5, 10,
     {E::Bulwark, E::Lancer, E::Drone, E::Drone, E::Lancer, E::Drone}, 170.0f,
     52.0f, 290.0f, 28.0f, 1.0f, 3, 340.0f, 0.08f},
    {"WAVE 3  IRON VANGUARD", "double armor, two lancer lines", false, 5, 11,
     {E::Bulwark, E::Bulwark, E::Lancer, E::Drone, E::Lancer, E::Drone}, 186.0f,
     60.0f, 320.0f, 30.0f, 0.82f, 4, 370.0f, 0.07f},
    {"FINAL WAVE  THE WARDEN", "shoot the core when the shield drops", true, 0, 0,
     {E::Drone, E::Drone, E::Drone, E::Drone, E::Drone, E::Drone}, 0.0f,
     0.0f, 0.0f, 0.0f, 0.0f, 0, 0.0f, 0.0f},
};
} // namespace

const WaveSpec &Wave(int index) {
    if (index < 0) index = 0;
    if (index >= WAVE_COUNT) index = WAVE_COUNT - 1;
    return WAVES[index];
}

} // namespace si
