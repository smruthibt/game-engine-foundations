#include "Upgrades.hpp"

#include <algorithm>

namespace si {

int Upgrades::Apply(PickupKind kind, const UpgradeRules &rules) {
    switch (kind) {
    case PickupKind::Shield:
        if (shield >= rules.maxShield) return rules.shieldOverflowPoints;
        ++shield;
        return 0;
    case PickupKind::Rapid:
        rapid = std::min(rapid + rules.rapidDuration, rules.maxTimed);
        return 0;
    case PickupKind::Spread:
        spread = std::min(spread + rules.spreadDuration, rules.maxTimed);
        return 0;
    }
    return 0;
}

void Upgrades::Tick(float dt) {
    if (dt <= 0.0f) return;
    rapid = std::max(0.0f, rapid - dt);
    spread = std::max(0.0f, spread - dt);
}

bool Upgrades::ConsumeShield() {
    if (shield <= 0) return false;
    --shield;
    return true;
}

float Upgrades::FireInterval(float base, float rapidInterval, float spreadFactor) const {
    float interval = RapidActive() ? rapidInterval : base;
    if (SpreadActive()) interval *= spreadFactor;
    return interval;
}

PickupKind ChoosePickup(float roll, const Upgrades &current, const UpgradeRules &rules) {
    const bool shieldFull = current.shield >= rules.maxShield;
    if (shieldFull) return roll < 0.5f ? PickupKind::Rapid : PickupKind::Spread;
    if (roll < 0.34f) return PickupKind::Shield;
    return roll < 0.67f ? PickupKind::Rapid : PickupKind::Spread;
}

} // namespace si
