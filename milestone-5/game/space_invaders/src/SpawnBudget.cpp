#include "SpawnBudget.hpp"

#include <algorithm>

namespace si {

const char *CategoryName(Category c) {
    switch (c) {
    case Category::Player: return "player";
    case Category::Invader: return "invader";
    case Category::Boss: return "boss";
    case Category::Barrier: return "barrier";
    case Category::PlayerShot: return "player shot";
    case Category::EnemyShot: return "enemy shot";
    case Category::Pickup: return "pickup";
    case Category::Effect: return "effect";
    case Category::Count: break;
    }
    return "?";
}

size_t Capacities::Total() const {
    size_t total = 0;
    for (size_t n : share) total += n;
    return total;
}

Capacities Capacities::Default() {
    Capacities c;
    c[Category::Player] = 4;       // the turret and its shield ring
    c[Category::Invader] = 60;     // the largest formation is 5 x 11 = 55
    c[Category::Boss] = 4;         // the boss and its shield
    c[Category::Barrier] = 180;    // 4 barriers x 44 cells = 176
    c[Category::PlayerShot] = 32;  // ~0.85 s flight / 0.13 s rapid interval x 3 spread = ~20
    c[Category::EnemyShot] = 64;   // a 4-volley fan (28) or a rain barrage (~22) plus stragglers
    c[Category::Pickup] = 4;       // at most one falls at a time; slack for tests
    c[Category::Effect] = 128;     // optional: sparks, flashes, afterimages
    return c;
}

void SpawnBudget::Acquire(Category c) {
    const size_t i = Index(c);
    ++live[i];
    peak[i] = std::max(peak[i], live[i] + pending[i]);
}

void SpawnBudget::Release(Category c) {
    const size_t i = Index(c);
    if (live[i] == 0) return;
    --live[i];
    ++pending[i];
}

void SpawnBudget::OnFlush() { pending.fill(0); }

void SpawnBudget::Reset() {
    live.fill(0);
    pending.fill(0);
}

size_t SpawnBudget::TotalHeld() const {
    size_t total = 0;
    for (size_t i = 0; i < CATEGORY_COUNT; ++i) total += live[i] + pending[i];
    return total;
}

} // namespace si
