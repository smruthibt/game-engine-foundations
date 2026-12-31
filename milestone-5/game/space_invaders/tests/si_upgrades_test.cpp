// Upgrades and pickups: stacking, caps, expiry on gameplay time (and not
// while paused or between waves), drop frequency limits.
#include "TestHarness.hpp"
#include "Upgrades.hpp"

using namespace si;
using sitest::Check;
using sitest::Near;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Upgrade and pickup verification\n");
    const UpgradeRules rules;

    sitest::Section("Timed upgrades stack with themselves, up to a cap, and expire");
    {
        Upgrades u;
        u.Apply(PickupKind::Rapid, rules);
        Check(Near(u.rapid, 8.0f) && u.RapidActive(), "rapid fire: 8 s");
        u.Apply(PickupKind::Rapid, rules);
        Check(Near(u.rapid, 12.0f), "collected again: +8 s, capped at 12 s", u.rapid);
        u.Tick(5.0f);
        Check(Near(u.rapid, 7.0f), "5 s of gameplay later: 7 s left", u.rapid);
        u.Tick(10.0f);
        Check(u.rapid == 0.0f && !u.RapidActive(), "and it expires at zero, never negative", u.rapid);
        u.Tick(-1.0f);
        Check(u.rapid == 0.0f, "a negative tick changes nothing");
    }

    sitest::Section("Rapid and spread stack with each other");
    {
        Upgrades u;
        const float base = 0.30f, rapid = 0.13f, factor = 1.3f;
        Check(Near(u.FireInterval(base, rapid, factor), 0.30f), "nothing active: the base interval");
        u.Apply(PickupKind::Spread, rules);
        Check(Near(u.FireInterval(base, rapid, factor), 0.39f), "spread alone: three shots, a little slower");
        u.Apply(PickupKind::Rapid, rules);
        Check(u.RapidActive() && u.SpreadActive() && Near(u.FireInterval(base, rapid, factor), 0.169f),
              "both: three-way shots at the rapid rate", u.FireInterval(base, rapid, factor));
        u.Tick(8.0f);
        Check(!u.RapidActive() && !u.SpreadActive(), "each runs out on its own clock");
    }

    sitest::Section("Shield charges");
    {
        Upgrades u;
        Check(u.Apply(PickupKind::Shield, rules) == 0 && u.Apply(PickupKind::Shield, rules) == 0 && u.shield == 2, "up to 2 charges");
        Check(u.Apply(PickupKind::Shield, rules) == rules.shieldOverflowPoints && u.shield == 2,
              "a third at the limit is worth bonus points instead", u.shield);
        u.Tick(100.0f);
        Check(u.shield == 2, "charges do not expire with time");
        Check(u.ConsumeShield() && u.shield == 1 && u.ConsumeShield() && !u.ConsumeShield() && u.shield == 0,
              "each absorbed hit uses one; none left, none used");
    }

    sitest::Section("Drop frequency is bounded");
    {
        const DropRules dr;
        DropGate g;
        Check(g.Allows(0, dr), "a fresh wave may drop");
        Check(!g.Allows(1, dr), "never while one is already falling");
        g.OnDrop();
        Check(!g.Allows(0, dr), "not again right away");
        g.Tick(dr.minInterval - 0.1f);
        Check(!g.Allows(0, dr), "not before the minimum interval");
        g.Tick(0.2f);
        Check(g.Allows(0, dr), "after it, yes");
        g.OnDrop();
        g.Tick(dr.minInterval);
        g.OnDrop();
        g.Tick(dr.minInterval);
        Check(!g.Allows(0, dr), "three drops in a wave is the most", g.thisWave);
        g.NewWave();
        Check(g.Allows(0, dr), "a new wave resets the count");
        Upgrades full;
        full.shield = rules.maxShield;
        bool noShield = true;
        for (int i = 0; i < 100; ++i) noShield = noShield && ChoosePickup(static_cast<float>(i) / 100.0f, full, rules) != PickupKind::Shield;
        Check(noShield, "a full shield is never offered another shield");
    }

    sitest::Section("In the game: expiry on gameplay time only");
    {
        sitest::Harness h;
        h.ToPlaying();
        const Rect me = h.G().PlayerBox();
        h.G().DebugSpawnPickup(PickupKind::Rapid, me.Center());
        h.Step();
        h.Step();
        Check(h.G().Stats().pickupsCollected == 1 && h.G().GetUpgrades().RapidActive(), "a pickup on the turret is collected");
        h.Run(4.0);
        const float after4 = h.G().GetUpgrades().rapid;
        Check(Near(after4, 8.0f - 4.0f - 1.0f / 60.0f, 0.05), "4 s of combat later, about 4 s are left", after4);
        h.G().TogglePause();
        h.Run(10.0);
        Check(h.G().GetUpgrades().rapid == after4, "10 s paused: not a moment used", h.G().GetUpgrades().rapid);
        h.G().TogglePause();
        h.Run(after4 + 0.1);
        Check(!h.G().GetUpgrades().RapidActive(), "resumed: it runs out after the time that was left");

        // Collected, and then the wave ends: the banners do not run it down.
        h.G().DebugSpawnPickup(PickupKind::Spread, h.G().PlayerBox().Center());
        h.Step();
        h.Step();
        const float spread = h.G().GetUpgrades().spread;
        h.G().DebugKillAllInvaders(false);
        h.Step();
        Check(h.G().State() == GameState::WaveClear, "the wave is cleared");
        const float atClear = h.G().GetUpgrades().spread;
        h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 10.0);
        Check(atClear > 0.0f && h.G().GetUpgrades().spread == atClear && Near(atClear, spread - 1.0f / 60.0f, 0.02),
              "the wave-clear and intro banners did not use any of the spread time", h.G().GetUpgrades().spread);
    }

    return sitest::Finish("si_upgrades_test");
}
