// The boss's brain: its phase sequence, which hits count, telegraphs that
// always come before an attack's first shot, and an escape route in every
// attack - measured from the shots the brain actually emits.
#include "Boss.hpp"
#include "TestHarness.hpp"

#include <algorithm>
#include <random>
#include <utility>
#include <vector>

using namespace si;
using sitest::Check;
using sitest::Near;

namespace {

constexpr float DT = 1.0f / 60.0f;

struct Sim {
    BossBrain brain;
    std::mt19937 rng;
    BossContext ctx;
    double t = 0.0;
    std::vector<BossShot> shots;   // everything emitted since the last clear

    explicit Sim(uint32_t seed, const BossTuning &tuning = {}) : rng(seed) {
        brain.Reset(tuning);
        ctx.cannon = {960.0f, BOSS_Y + BOSS_H - 10.0f};
        ctx.playerCenterX = 960.0f;
        brain.Begin();
    }
    void Step(float dt = DT) {
        for (const BossShot &s : brain.Update(dt, ctx, rng)) shots.push_back(s);
        t += dt;
    }
    template <class F>
    bool Until(F &&done, double limit = 60.0) {
        for (long i = 0; i < std::lround(limit / DT); ++i) {
            if (done()) return true;
            Step();
        }
        return done();
    }
};

// Where a shot crosses the turret's row: the x span it covers between the
// turret's top and bottom edges, widened by its own half width.
std::pair<float, float> CrossingSpan(const BossShot &s, float halfWidth) {
    auto xAt = [&](float y) { return s.origin.x + s.velocity.x * (y - s.origin.y) / s.velocity.y; };
    const float a = xAt(PLAYER_Y), b = xAt(PLAYER_Y + PLAYER_H);
    return {std::min(a, b) - halfWidth, std::max(a, b) + halfWidth};
}

// The widest stretch of the field that no span covers.
float WidestGap(std::vector<std::pair<float, float>> spans, float left, float right) {
    std::sort(spans.begin(), spans.end());
    float best = 0.0f, cursor = left;
    for (const auto &s : spans) {
        if (s.first > cursor) best = std::max(best, std::min(s.first, right) - cursor);
        cursor = std::max(cursor, s.second);
        if (cursor >= right) break;
    }
    if (cursor < right) best = std::max(best, right - cursor);
    return best;
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Boss verification\n");
    const BossTuning tune;

    sitest::Section("The phase sequence");
    {
        Sim sim(1);
        Check(sim.brain.Phase() == BossPhase::Entering && sim.brain.Shielded(), "Begin(): entering, shielded");
        sim.Until([&] { return sim.brain.Phase() != BossPhase::Entering; });
        Check(Near(sim.t, tune.enterTime, DT * 1.5) && sim.shots.empty(), "slides in for 2.4 s without firing", sim.t);
        Check(sim.brain.Phase() == BossPhase::Shielded && sim.brain.Attack() == BossAttack::Fan &&
                  sim.brain.Stage() == AttackStage::Telegraph,
              "then shields up and telegraphs its first attack, a fan volley");
        sim.Until([&] { return sim.brain.Stage() != AttackStage::Telegraph; });
        Check(sim.brain.Stage() == AttackStage::Firing || sim.brain.Stage() == AttackStage::Recover, "the warning ends, the attack begins");
        sim.Until([&] { return sim.brain.Phase() == BossPhase::Vulnerable; });
        const size_t expected = static_cast<size_t>(tune.fanVolleys * (tune.fanBullets - tune.fanGap));
        Check(sim.shots.size() == expected, "3 volleys of 9 orbs with 2 left out: 21 shots", sim.shots.size(), expected);
        const double opened = sim.t;
        sim.Until([&] { return sim.brain.Phase() != BossPhase::Vulnerable; });
        Check(Near(sim.t - opened, tune.vulnerableTime, DT * 1.5), "the core stays exposed for its window", sim.t - opened);
        Check(sim.brain.Phase() == BossPhase::Shielded && sim.brain.Attack() == BossAttack::Rain, "then shields up again: rain lanes next");
        sim.Until([&] { return sim.brain.Phase() == BossPhase::Vulnerable; });
        sim.Until([&] { return sim.brain.Phase() == BossPhase::Shielded; });
        Check(sim.brain.Attack() == BossAttack::Fan && sim.brain.Attacks() == 3, "and the attacks alternate");
    }

    sitest::Section("Which hits count");
    {
        Sim sim(2);
        Check(sim.brain.TakeHit(1) == BossHit::Deflected && sim.brain.Hp() == tune.maxHp, "entering: deflected, no damage");
        sim.Until([&] { return sim.brain.Phase() == BossPhase::Shielded; });
        Check(sim.brain.TakeHit(5) == BossHit::Deflected && sim.brain.Hp() == tune.maxHp, "shielded: deflected, no damage");
        sim.Until([&] { return sim.brain.Vulnerable(); });
        Check(sim.brain.TakeHit(1) == BossHit::Damaged && sim.brain.Hp() == tune.maxHp - 1, "exposed: one damage per hit");
        Check(!sim.brain.Enraged(), "not enraged above half health");
        while (sim.brain.Hp() > tune.maxHp / 2) sim.brain.TakeHit(1);
        Check(sim.brain.Enraged(), "enraged at half health", sim.brain.Hp());
        int killed = 0;
        for (int i = 0; i < 100; ++i) killed += sim.brain.TakeHit(1) == BossHit::Killed ? 1 : 0;
        Check(killed == 1 && sim.brain.Defeated() && sim.brain.Hp() == 0, "Killed is reported exactly once", killed);
        Check(sim.brain.TakeHit(1) == BossHit::Ignored, "the wreck ignores further shots");
        sim.shots.clear();
        for (int i = 0; i < 300; ++i) sim.Step();
        Check(sim.shots.empty(), "and fires nothing more");
    }

    sitest::Section("Every attack is telegraphed before its first shot");
    {
        bool allLate = true;
        int attacks = 0;
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            Sim sim(seed);
            double started = -1.0;
            float warning = 0.0f;
            for (int i = 0; i < 60 * 60; ++i) {
                const size_t before = sim.shots.size();
                sim.Step();
                if (sim.brain.Signals().attackStarted) {
                    started = sim.t;
                    warning = sim.brain.TelegraphTime();
                    ++attacks;
                }
                if (started >= 0.0 && sim.shots.size() > before && sim.brain.Phase() == BossPhase::Shielded) {
                    allLate = allLate && sim.t - started >= warning - DT * 0.5;
                    started = -1.0;
                }
            }
        }
        Check(allLate && attacks > 40, "over 20 one-minute fights, no attack fired before its warning ran out", attacks);
    }

    sitest::Section("The fan always leaves a way through");
    {
        float worst = 1e9f;
        bool wedgeClear = true;
        const float cannons[3] = {FIELD_LEFT + 40.0f + BOSS_W * 0.5f, 960.0f, FIELD_RIGHT - 40.0f - BOSS_W * 0.5f};
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            for (float cx : cannons) {
                Sim sim(seed);
                sim.ctx.cannon.x = cx;
                sim.Until([&] { return sim.brain.Attack() == BossAttack::Fan && sim.brain.Stage() == AttackStage::Telegraph; });
                sim.shots.clear();
                sim.Until([&] { return sim.brain.Phase() == BossPhase::Vulnerable; });
                std::vector<std::pair<float, float>> spans;
                for (const BossShot &s : sim.shots) spans.push_back(CrossingSpan(s, 9.0f));
                worst = std::min(worst, WidestGap(spans, FIELD_LEFT, FIELD_RIGHT));
                // The green wedge the telegraph draws must hold no orb of any volley.
                std::vector<float> full;
                BossBrain::FanAngles(tune.fanBullets, tune.fanSpreadDeg, 0.0f, tune.fanBullets, 0, full);
                const int g = sim.brain.FanGapStart();
                const float step = full[1] - full[0];
                const float lo = full[static_cast<size_t>(g - 1)] + 0.5f * step, hi = full[static_cast<size_t>(g + tune.fanGap)];
                for (const BossShot &s : sim.shots) {
                    const float a = std::atan2(s.velocity.x, s.velocity.y);
                    if (a > lo + 1e-4f && a < hi - 1e-4f) wedgeClear = false;
                }
            }
        }
        Check(worst >= 2.0f * PLAYER_W, "every volley of 600 fans leaves a gap at least twice the turret's width on its row", worst);
        Check(wedgeClear, "and the telegraphed safe wedge never holds an orb");
    }

    sitest::Section("Rain lanes always leave a reachable safe window");
    {
        const float laneW = BossBrain::LaneWidth(tune.rainLanes, FIELD_LEFT, FIELD_RIGHT);
        const float reach = 480.0f * tune.rainTelegraph * tune.reachFactor;
        bool reachable = true;
        std::mt19937 rng(9);
        for (float px = FIELD_LEFT + PLAYER_W * 0.5f; px <= FIELD_RIGHT - PLAYER_W * 0.5f; px += 7.0f) {
            for (int k = 0; k < 20; ++k) {
                const int s = BossBrain::ChooseSafeStart(tune.rainLanes, tune.rainSafeLanes, px, PLAYER_W, reach, FIELD_LEFT, FIELD_RIGHT, rng);
                const float lo = FIELD_LEFT + static_cast<float>(s) * laneW + PLAYER_W * 0.5f;
                const float hi = FIELD_LEFT + static_cast<float>(s + tune.rainSafeLanes) * laneW - PLAYER_W * 0.5f;
                const float distance = px < lo ? lo - px : (px > hi ? px - hi : 0.0f);
                reachable = reachable && s >= 0 && s + tune.rainSafeLanes <= tune.rainLanes && distance <= reach;
            }
        }
        Check(reachable, "from anywhere on the field, the safe window is within reach at normal speed during the warning");
        Check(laneW * tune.rainSafeLanes >= 2.0f * PLAYER_W, "and it is wider than two turrets", laneW * tune.rainSafeLanes);

        bool outside = true;
        size_t bolts = 0;
        for (uint32_t seed = 1; seed <= 100; ++seed) {
            Sim sim(seed);
            sim.ctx.playerCenterX = FIELD_LEFT + 100.0f + static_cast<float>(seed % 15) * 100.0f;
            sim.Until([&] { return sim.brain.Attack() == BossAttack::Rain && sim.brain.Stage() == AttackStage::Telegraph; });
            sim.shots.clear();
            sim.Until([&] { return sim.brain.Phase() == BossPhase::Vulnerable; });
            const float winLo = FIELD_LEFT + static_cast<float>(sim.brain.RainSafeStart()) * laneW;
            const float winHi = winLo + laneW * static_cast<float>(tune.rainSafeLanes);
            for (const BossShot &s : sim.shots) {
                if (s.orb) continue;
                ++bolts;
                const float half = tune.rainShotWidth * 0.5f;
                if (s.origin.x + half > winLo && s.origin.x - half < winHi) outside = false;
                if (s.velocity.x != 0.0f) outside = false;
            }
        }
        Check(outside && bolts > 1000, "1000+ bolts in 100 barrages: not one falls in, or grazes, the safe window", bolts);
    }

    sitest::Section("Exposed, it fires only slow orbs aimed at the turret");
    {
        Sim sim(3);
        sim.ctx.playerCenterX = 400.0f;
        sim.Until([&] { return sim.brain.Vulnerable(); });
        sim.shots.clear();
        sim.Until([&] { return !sim.brain.Vulnerable(); });
        bool aimed = !sim.shots.empty();
        for (const BossShot &s : sim.shots) {
            const float x = s.origin.x + s.velocity.x * (PLAYER_Y - s.origin.y) / s.velocity.y;
            aimed = aimed && s.orb && Near(x, 400.0f, 1.0) && Near(std::hypot(s.velocity.x, s.velocity.y), tune.aimSpeed, 0.5);
        }
        Check(aimed, "every orb heads for where the turret was, at 290 px/s - one step sideways dodges it", sim.shots.size());

        Sim angry(4);
        angry.Until([&] { return angry.brain.Vulnerable(); });
        while (!angry.brain.Enraged()) angry.brain.TakeHit(1);
        angry.Until([&] { return !angry.brain.Vulnerable(); });
        angry.Until([&] { return angry.brain.Vulnerable(); });
        const double opened = angry.t;
        angry.Until([&] { return !angry.brain.Vulnerable(); });
        Check(Near(angry.t - opened, tune.vulnerableTimeEnraged, DT * 1.5), "enraged, the exposed window is shorter", angry.t - opened);
    }

    return sitest::Finish("si_boss_test");
}
