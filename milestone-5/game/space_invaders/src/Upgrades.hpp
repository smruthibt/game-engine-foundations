#pragma once

// Pickups and the upgrades they grant: game-specific rules, pure logic.
//
//   Shield   a charge that absorbs one hit. Up to 2 held; collecting one at
//            the limit is worth bonus points instead. Charges do not expire.
//   Rapid    shorter fire interval for 8 s of gameplay time.
//   Spread   three-way shots for 8 s of gameplay time.
// Timed upgrades stack with each other (rapid + spread at once) and with
// themselves: collecting one that is active ADDS its duration, capped at 12 s.
// They count down only while combat runs - never while paused, and not during
// wave banners - and expire at zero.

#include "Layout.hpp"

#include <cstddef>

namespace si {

struct UpgradeRules {
    float rapidDuration = 8.0f;
    float spreadDuration = 8.0f;
    float maxTimed = 12.0f;
    int maxShield = 2;
    int shieldOverflowPoints = 250;
};

struct Upgrades {
    float rapid = 0.0f;    // seconds left
    float spread = 0.0f;   // seconds left
    int shield = 0;        // charges held

    // Returns bonus points (a shield collected at the limit), else 0.
    int Apply(PickupKind kind, const UpgradeRules &rules);
    void Tick(float dt);
    bool ConsumeShield();
    void Reset() { *this = Upgrades{}; }

    bool RapidActive() const { return rapid > 0.0f; }
    bool SpreadActive() const { return spread > 0.0f; }

    // Seconds between shots with whatever is active.
    float FireInterval(float base, float rapidInterval, float spreadFactor) const;
};

// How often pickups may appear: at most `maxLive` falling at once, at most
// `maxPerWave` per wave, and at least `minInterval` seconds of gameplay time
// between drops. A kill rolls for a drop only when all three allow it.
struct DropRules {
    float minInterval = 7.0f;
    int maxPerWave = 3;
    size_t maxLive = 1;
};

struct DropGate {
    float sinceLast = 1e9f;
    int thisWave = 0;

    bool Allows(size_t live, const DropRules &rules) const {
        return live < rules.maxLive && thisWave < rules.maxPerWave && sinceLast >= rules.minInterval;
    }
    void OnDrop() { sinceLast = 0.0f; ++thisWave; }
    void NewWave() { thisWave = 0; }
    void Tick(float dt) { sinceLast += dt; }
    void Reset() { *this = DropGate{}; }
};

// Which pickup a drop is, from a roll in [0, 1). A shield is not offered
// while the shield is already full.
PickupKind ChoosePickup(float roll, const Upgrades &current, const UpgradeRules &rules);

} // namespace si
