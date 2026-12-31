// Whole-game flow on fixed steps: wave layouts, marching, single application
// of damage/death/score/drops, barriers and their gaps, the turret's lives,
// wave transitions, the boss fight, victory, defeat, pause rules, a complete
// restart, and determinism.
#include "TestHarness.hpp"

#include <set>
#include <vector>

using namespace si;
using engine::GameObject;
using engine::ObjectId;
using engine::Transform;
using sitest::Check;
using sitest::Count;
using sitest::CountShots;
using sitest::Harness;
using sitest::Near;

namespace {

const BarrierCell *CellAt(const engine::World &w, float x, float y) {
    const BarrierCell *found = nullptr;
    w.Each<Transform, BarrierCell>([&](const GameObject &, const Transform &t, const BarrierCell &c) {
        if (x > t.Left() && x < t.Right() && y > t.Top() && y < t.Bottom()) found = &c;
    });
    return found;
}

int CellsInColumn(const engine::World &w, float x) {
    int n = 0;
    w.Each<Transform, BarrierCell>([&](const GameObject &, const Transform &t, const BarrierCell &) {
        if (x > t.Left() && x < t.Right()) ++n;
    });
    return n;
}

std::vector<Vec2> InvaderPositions(const engine::World &w) {
    std::vector<Vec2> out;
    w.Each<Transform, Invader>([&](const GameObject &, const Transform &t, const Invader &) { out.push_back(t.position); });
    return out;
}

// A clean scene: every formation invader gone (no score) and a sentinel far
// from everything, so the wave does not end.
void Isolate(Harness &h) {
    h.G().DebugKillAllInvaders(false);
    h.G().DebugSpawnInvader(EnemyType::Drone, FIELD_LEFT + 10.0f, FIELD_TOP + 20.0f, 99, 0);
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Game flow verification\n");

    sitest::Section("Every wave starts with a full formation and four barriers");
    {
        const int expected[3] = {40, 50, 55};
        for (int w = 0; w < 3; ++w) {
            Harness h;
            h.G().DebugStartWave(w);
            std::set<int> rows, cols, types;
            h.G().GetWorld().Each<Invader>([&](const GameObject &, const Invader &inv) {
                rows.insert(inv.row);
                cols.insert(inv.column);
                types.insert(static_cast<int>(inv.type));
            });
            std::set<int> barriers;
            h.G().GetWorld().Each<BarrierCell>([&](const GameObject &, const BarrierCell &c) { barriers.insert(c.barrier); });
            char name[96];
            std::snprintf(name, sizeof name, "wave %d: %d invaders in %zu rows x %zu columns, %zu types; 176 cells in 4 barriers", w + 1,
                          expected[w], rows.size(), cols.size(), types.size());
            Check(Count<Invader>(h.G().GetWorld()) == expected[w] && rows.size() >= 3 && cols.size() >= 8 &&
                      Count<BarrierCell>(h.G().GetWorld()) == 176 && barriers.size() == 4,
                  name);
            if (w >= 1) Check(types.size() == 3, "  with standard, armored and shooter types");
        }
        Harness boss;
        boss.G().DebugStartWave(3);
        Check(boss.G().BossWave() && boss.G().BossId() != engine::NO_OBJECT && Count<Invader>(boss.G().GetWorld()) == 0 &&
                  Count<BossPart>(boss.G().GetWorld()) == 2,
              "wave 4 is the boss (and its shield), no formation");
    }

    sitest::Section("The formation waits out the intro, then marches across and down");
    {
        Config cfg = sitest::Quiet();
        cfg.formationMoves = true;
        Harness h(cfg);
        h.G().Start();
        const auto atStart = InvaderPositions(h.G().GetWorld());
        h.Run(1.0);
        Check(h.G().State() == GameState::WaveIntro && InvaderPositions(h.G().GetWorld())[0].x == atStart[0].x,
              "during the intro banner nothing moves");
        h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 5.0);
        const FormationBounds b0 = h.G().CurrentBounds();
        h.Run(1.0);
        const FormationBounds b1 = h.G().CurrentBounds();
        Check(b1.left > b0.left && Near(b1.top, b0.top), "it marches right, level", b1.left - b0.left);
        h.RunUntil([&] { return h.G().Motion().descents == 1; }, 120.0);
        const FormationBounds b2 = h.G().CurrentBounds();
        Check(h.G().Motion().direction == -1 && Near(b2.top, b0.top + Wave(0).descend, 0.01) && b2.right <= FIELD_RIGHT,
              "at the right wall it turns and steps down once", b2.top - b0.top);
        h.Run(2.0);
        Check(h.G().Motion().descents == 1 && Near(h.G().CurrentBounds().top, b2.top, 0.01), "and keeps that row as it marches back");
    }

    sitest::Section("It speeds up as invaders fall");
    {
        Harness h;
        h.ToPlaying();
        h.Step();
        const float base = h.G().FormationSpeedNow();
        int shot = 0;
        h.G().GetWorld().Each<Transform, Invader>([&](GameObject &, Transform &t, Invader &inv) {
            if (inv.type == EnemyType::Drone && shot < 20) {
                h.G().DebugSpawnProjectile(Team::Player, t.Center(), {0.0f, -1150.0f});
                ++shot;
            }
        });
        h.Step();
        h.Step();
        Check(h.G().FormationAlive() == 20 && h.G().FormationSpeedNow() > base * 1.4f, "half the formation gone: much faster",
              base, h.G().FormationSpeedNow());
    }

    sitest::Section("Damage, death, score and drops happen once");
    {
        Config cfg = sitest::Quiet();
        cfg.pickupChanceOverride = 1.0f;
        Harness h(cfg);
        h.ToPlaying();
        Isolate(h);
        const ObjectId drone = h.G().DebugSpawnInvader(EnemyType::Drone, 900.0f, 400.0f, 0, 0);
        h.G().DebugSpawnProjectile(Team::Player, {930.0f, 452.0f}, {0.0f, -1150.0f});
        h.G().DebugSpawnProjectile(Team::Player, {930.0f, 452.0f}, {0.0f, -1150.0f});
        const int score = h.G().Score();
        h.Step();
        Check(h.G().GetWorld().Find(drone) == nullptr, "two shots reach one drone in the same frame: it dies");
        Check(h.G().Score() == score + 10 && h.G().Stats().enemiesKilled == 1, "scored once (+10), counted once", h.G().Score() - score);
        Check(h.G().Stats().pickupsSpawned == 1, "with a 100% drop chance, one pickup - not two");
        Check(CountShots(h.G().GetWorld(), Team::Player) == 1, "the second shot was not spent on the dying drone: it flies on");
        h.Run(1.0);

        const ObjectId bulwark = h.G().DebugSpawnInvader(EnemyType::Bulwark, 600.0f, 400.0f, 1, 0);
        for (int i = 0; i < 4; ++i) h.G().DebugSpawnProjectile(Team::Player, {630.0f, 452.0f}, {0.0f, -1150.0f});
        const int before = h.G().Score();
        h.Step();
        Check(h.G().GetWorld().Find(bulwark) == nullptr && h.G().Score() == before + 30 && h.G().Stats().enemiesKilled == 2,
              "four shots into a 3-hit bulwark in one frame: three hit, it dies once, +30", h.G().Score() - before);
        Check(CountShots(h.G().GetWorld(), Team::Player) == 1, "and the fourth passes on");
        h.Run(1.0);

        const ObjectId upper = h.G().DebugSpawnInvader(EnemyType::Drone, 300.0f, 300.0f, 2, 0);
        const ObjectId lower = h.G().DebugSpawnInvader(EnemyType::Drone, 300.0f, 400.0f, 2, 1);
        h.G().DebugSpawnProjectile(Team::Player, {330.0f, 600.0f}, {0.0f, -1150.0f});
        h.Run(0.5);
        Check(h.G().GetWorld().Find(lower) == nullptr && h.G().GetWorld().Find(upper) != nullptr &&
                  CountShots(h.G().GetWorld(), Team::Player) == 0,
              "one shot up a column stops at the first invader it meets");
    }

    sitest::Section("Barriers absorb shots, and destroyed cells leave real gaps");
    {
        Harness h;
        h.ToPlaying();
        const float x = 757.0f;   // barrier 2's sixth column: four cells deep
        h.G().DebugSetPlayerX(x - PLAYER_W * 0.5f);
        Check(CellsInColumn(h.G().GetWorld(), x) == 4, "the column starts with four cells");
        h.G().DebugSpawnProjectile(Team::Enemy, {x, 700.0f}, {0.0f, 400.0f});
        h.Run(0.5);
        const BarrierCell *top = CellAt(h.G().GetWorld(), x, 783.0f);
        Check(top && top->hp == 1 && h.G().Stats().livesLost == 0, "an enemy shot at the turret is stopped by the barrier in front");
        for (int i = 0; i < 7; ++i) {
            h.G().DebugSpawnProjectile(Team::Enemy, {x, 700.0f}, {0.0f, 400.0f});
            h.Run(0.5);
        }
        Check(CellsInColumn(h.G().GetWorld(), x) == 0 && h.G().Stats().livesLost == 0,
              "eight shots wear the whole column away (2 hits a cell), the turret untouched", CellsInColumn(h.G().GetWorld(), x));
        h.G().DebugSpawnProjectile(Team::Enemy, {x, 700.0f}, {0.0f, 400.0f});
        h.Run(0.6);
        Check(h.G().Stats().livesLost == 1, "the ninth goes through the gap and hits the turret");

        h.G().DebugSpawnProjectile(Team::Player, {1177.0f, 900.0f}, {0.0f, -1150.0f});
        h.Run(0.3);
        const BarrierCell *own = CellAt(h.G().GetWorld(), 1177.0f, 825.0f);
        Check(own && own->hp == 1, "player shots damage barriers too (from below, the lowest cell first)");
    }

    sitest::Section("No tunnelling at the largest frame step");
    {
        Harness h;
        h.ToPlaying(0.05f);
        const float x = 1597.0f;   // barrier 4's sixth column
        h.G().DebugSpawnProjectile(Team::Enemy, {x, 600.0f}, {0.0f, 6000.0f});   // 300 px per 0.05 s step
        for (int i = 0; i < 4; ++i) h.Step(0.05f);
        const BarrierCell *top = CellAt(h.G().GetWorld(), x, 783.0f);
        const BarrierCell *next = CellAt(h.G().GetWorld(), x, 797.0f);
        Check(top && top->hp == 1 && next && next->hp == 2, "a 6000 px/s shot still stops at the first 14 px cell, and only that one");
        Check(CountShots(h.G().GetWorld(), Team::Enemy) == 0, "and is gone");
    }

    sitest::Section("Enemy shots pass through invaders");
    {
        Harness h;
        h.ToPlaying();
        Isolate(h);
        const ObjectId drone = h.G().DebugSpawnInvader(EnemyType::Drone, 1400.0f, 300.0f, 0, 0);
        h.G().DebugSpawnProjectile(Team::Enemy, {1430.0f, 290.0f}, {0.0f, 400.0f});
        h.Run(0.3);
        const GameObject *d = h.G().GetWorld().Find(drone);
        Check(d && d->Get<Invader>()->hp == 1 && h.G().Score() == 0, "an enemy shot never hurts its own side");
    }

    sitest::Section("Pickups: collected once, missed ones cleaned up");
    {
        Harness h;
        h.ToPlaying();
        h.G().DebugSpawnPickup(PickupKind::Rapid, h.G().PlayerBox().Center());
        h.Run(0.2);
        Check(h.G().Stats().pickupsCollected == 1 && Near(h.G().GetUpgrades().rapid, 8.0f - 11.0f / 60.0f, 0.02),
              "touching the turret for many frames applies it once", h.G().GetUpgrades().rapid);
        h.G().DebugSpawnPickup(PickupKind::Spread, {300.0f, 950.0f});
        h.Run(1.0);
        Check(h.G().Stats().pickupsMissed == 1 && Count<Pickup>(h.G().GetWorld()) == 0, "one that falls past the turret is removed");
    }

    sitest::Section("Lives, protection and respawn");
    {
        Harness h;
        h.ToPlaying();
        const Vec2 c = h.G().PlayerBox().Center();
        for (int i = 0; i < 3; ++i) h.G().DebugSpawnProjectile(Team::Enemy, c, {0.0f, 300.0f});
        h.Step();
        Check(h.G().Lives() == 2 && h.G().Stats().livesLost == 1 && h.G().Stats().hitsWhileProtected == 0,
              "three shots at once cost one life (the turret is down at once; the rest find nothing)");
        h.Run(0.5);
        h.G().TogglePause();
        h.Run(3.0);
        Check(h.G().PlayerDown() && h.G().GameEvents().Pending() == 1, "paused while down: the engine's pending spawn event waits");
        h.G().TogglePause();
        const double resumedAt = h.G().SimSeconds();
        h.RunUntil([&] { return !h.G().PlayerDown(); }, 3.0);
        Check(sitest::Near(h.G().SimSeconds() - resumedAt, 0.5, 0.05), "resumed: it comes back after the half second that was left",
              h.G().SimSeconds() - resumedAt);
        Check(h.G().Protection() > 1.5f && Near(h.G().PlayerBox().Center().x, (FIELD_LEFT + FIELD_RIGHT) * 0.5f, 0.5),
              "on its SpawnPoint in the middle (systems::PlaceAtSpawn), protected", h.G().Protection());
        const engine::Respawn *rs = h.G().GetWorld().Find(h.G().PlayerId())->Get<engine::Respawn>();
        Check(rs && rs->deaths == h.G().Stats().livesLost, "the engine's RespawnEvents counted the same one death", rs ? rs->deaths : -1);
        for (int i = 0; i < 3; ++i) h.G().DebugSpawnProjectile(Team::Enemy, h.G().PlayerBox().Center(), {0.0f, 300.0f});
        h.Step();
        Check(h.G().Lives() == 2 && h.G().Stats().hitsWhileProtected == 3, "protected: shots are absorbed, no life lost");
        h.Run(2.5);
        h.G().DebugSpawnPickup(PickupKind::Shield, h.G().PlayerBox().Center());
        h.Run(0.1);
        h.G().DebugSpawnProjectile(Team::Enemy, h.G().PlayerBox().Center(), {0.0f, 300.0f});
        h.Step();
        Check(h.G().Lives() == 2 && h.G().Stats().shieldBlocks == 1 && h.G().GetUpgrades().shield == 0,
              "a shield charge takes a hit instead of a life");
    }

    sitest::Section("Defeat: out of lives");
    {
        Harness h;
        h.ToPlaying();
        h.G().DebugSetLives(1);
        h.G().DebugSpawnProjectile(Team::Enemy, h.G().PlayerBox().Center(), {0.0f, 300.0f});
        h.Step();
        Check(h.G().State() == GameState::Defeat && h.G().GetDefeatReason() == DefeatReason::Lives && h.G().Lives() == 0,
              "the last life lost is defeat");
        Check(!h.G().TogglePause(), "the end screen cannot be paused");
        h.Run(2.0);
        const GameObject *turret = h.G().GetWorld().Find(h.G().PlayerId());
        Check(h.G().State() == GameState::Defeat && turret && !turret->Get<engine::Renderable>()->visible,
              "and stays defeat; the wrecked turret never reappears");
    }

    sitest::Section("Defeat: the formation reaches the defensive line");
    {
        Harness h;
        h.ToPlaying();
        const FormationBounds b = h.G().CurrentBounds();
        h.G().DebugShiftFormation(0.0f, BARRIER_TOP + 30.0f - b.bottom);
        h.Step();
        Check(h.G().State() == GameState::Playing && Count<BarrierCell>(h.G().GetWorld()) < 176,
              "invaders sinking into the barriers eat through them", Count<BarrierCell>(h.G().GetWorld()));
        h.G().DebugShiftFormation(0.0f, DEFENSE_LINE_Y - h.G().CurrentBounds().bottom + 1.0f);
        h.Step();
        Check(h.G().State() == GameState::Defeat && h.G().GetDefeatReason() == DefeatReason::Landed, "crossing the line is defeat");
    }

    sitest::Section("Waves: clear, transition, rebuild");
    {
        Harness h(Config{});   // enemy fire on, formation moving: the real rules
        h.ToPlaying();
        h.Run(3.0);
        h.G().DebugSpawnProjectile(Team::Enemy, {300.0f, 500.0f}, {0.0f, 100.0f});
        h.G().DebugSpawnPickup(PickupKind::Rapid, {1500.0f, 300.0f});
        const int score = h.G().Score();
        h.G().DebugKillAllInvaders(true);
        h.Step();
        Check(h.G().State() == GameState::WaveClear && h.G().Score() - score == 10 * 30 + 30 * 10,
              "the last invader down: wave cleared, every kill scored by type (10 bulwarks x 30 + 30 drones x 10)",
              h.G().Score() - score);
        Check(CountShots(h.G().GetWorld(), Team::Enemy) == 0 && CountShots(h.G().GetWorld(), Team::Player) == 0 &&
                  Count<Pickup>(h.G().GetWorld()) == 0,
              "stray shots and pickups are cleared");
        h.RunUntil([&] { return h.G().State() == GameState::WaveIntro; }, 5.0);
        Check(h.G().WaveIndex() == 1 && Count<Invader>(h.G().GetWorld()) == 50 && Count<BarrierCell>(h.G().GetWorld()) == 176,
              "after the banner: wave 2, 50 invaders, barriers rebuilt");
        for (int w = 1; w <= 2; ++w) {
            h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 5.0);
            h.G().DebugKillAllInvaders(true);
            h.RunUntil([&] { return h.G().State() == GameState::WaveIntro; }, 5.0);
        }
        Check(h.G().WaveIndex() == 3 && h.G().BossWave() && h.G().Stats().wavesCleared == 3, "three formation waves, then the boss");
    }

    sitest::Section("The boss: shielded, exposed, defeated, victory");
    {
        Config cfg;
        cfg.boss.maxHp = 3;
        Harness h(cfg);
        h.G().DebugStartWave(3);
        h.G().DebugSetLives(99);   // its attacks are real; this test is about the boss
        h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 5.0);
        Check(h.G().Boss().Phase() == BossPhase::Entering, "after the warning banner, the boss slides in");
        h.Run(0.5);
        const auto shieldCenter = [&]() {
            Vec2 c;
            h.G().GetWorld().Each<Transform, BossPart>([&](const GameObject &, const Transform &t, const BossPart &p) {
                if (p.shield) c = t.Center();
            });
            return c;
        };
        h.G().DebugSpawnProjectile(Team::Player, shieldCenter(), {0.0f, -1150.0f});
        h.Step();
        Check(h.G().Stats().bossDeflects == 1 && h.G().Boss().Hp() == 3, "shielded: the shot is deflected, no damage");
        h.RunUntil([&] { return h.G().Boss().Vulnerable(); }, 20.0);
        Check(h.G().Boss().Vulnerable(), "after its telegraphed attack, the shield drops");
        const Vec2 core = h.G().GetWorld().Find(h.G().BossId())->Get<Transform>()->Center();
        const int score = h.G().Score();
        for (int i = 0; i < 5; ++i) h.G().DebugSpawnProjectile(Team::Player, core, {0.0f, -1150.0f});
        h.Step();
        Check(h.G().Boss().Defeated() && h.G().Score() == score + 1000 && h.G().Stats().bossHits == 3,
              "exposed: three hits destroy it, +1000 once; the other two shots pass the wreck", h.G().Score() - score);
        h.RunUntil([&] { return h.G().State() == GameState::Victory; }, 5.0);
        Check(h.G().State() == GameState::Victory && Count<BossPart>(h.G().GetWorld()) == 0, "after its death throes: victory");
        Check(!h.G().TogglePause(), "victory cannot be paused");
    }

    sitest::Section("Restart resets everything, from any state");
    {
        Harness fresh;
        fresh.G().Start();
        const auto freshPositions = InvaderPositions(fresh.G().GetWorld());

        Config moving = sitest::Quiet();
        moving.formationMoves = true;
        Harness h(moving);
        h.ToPlaying();
        h.Press(SDL_SCANCODE_SPACE);
        h.Press(SDL_SCANCODE_RIGHT);
        h.Run(4.0);
        h.G().DebugSpawnProjectile(Team::Player, InvaderPositions(h.G().GetWorld()).back(), {0.0f, -1150.0f});
        h.G().DebugSpawnPickup(PickupKind::Rapid, h.G().PlayerBox().Center());
        h.G().DebugSpawnPickup(PickupKind::Shield, {400.0f, 600.0f});
        h.Run(0.2);
        h.G().RequestDash(-1);
        h.G().DebugSpawnProjectile(Team::Enemy, h.G().PlayerBox().Center(), {0.0f, 300.0f});
        h.Step();
        h.G().TogglePause();
        Check(h.G().Score() > 0 && h.G().Lives() < 3 && h.G().GetUpgrades().RapidActive() && h.G().Paused(),
              "a game in progress: scored, hit, upgraded, mid-dash, paused");
        h.Release(SDL_SCANCODE_SPACE);
        h.Release(SDL_SCANCODE_RIGHT);
        h.G().Restart();
        const Game &g = h.G();
        Check(!g.Paused() && !h.clock.IsPaused(), "R unpauses the timeline");
        Check(g.State() == GameState::WaveIntro && g.WaveIndex() == 0 && g.Score() == 0 && g.Lives() == 3, "wave 1, score 0, three lives");
        Check(!g.GetUpgrades().RapidActive() && !g.GetUpgrades().SpreadActive() && g.GetUpgrades().shield == 0, "no upgrades");
        Check(g.DashCooldown() == 0.0f && !g.Dashing() && g.FireCooldown() == 0.0f && g.Protection() == 0.0f && !g.PlayerDown(),
              "no cooldowns, no protection, the turret up");
        Check(CountShots(g.GetWorld(), Team::Player) == 0 && CountShots(g.GetWorld(), Team::Enemy) == 0 && Count<Pickup>(g.GetWorld()) == 0 &&
                  Count<Effect>(g.GetWorld()) == 0,
              "no shots, pickups or effects left over");
        Check(Count<BarrierCell>(g.GetWorld()) == 176 && InvaderPositions(g.GetWorld()).size() == freshPositions.size(),
              "barriers whole, a full formation");
        bool same = InvaderPositions(g.GetWorld()).size() == freshPositions.size();
        const auto now = InvaderPositions(g.GetWorld());
        for (size_t i = 0; same && i < now.size(); ++i) same = now[i].x == freshPositions[i].x && now[i].y == freshPositions[i].y;
        Check(same && g.Motion().descents == 0 && g.Motion().direction == 1, "in exactly the place a fresh game puts it");
        Check(g.Boss().Phase() == BossPhase::Absent && g.Stats().restarts == 1 && g.Stats().shotsFired == 0, "the boss reset, the stats too");
    }

    sitest::Section("Determinism");
    {
        auto play = [](uint32_t seed) {
            Config cfg;
            cfg.seed = seed;
            Harness h(cfg);
            h.ToPlaying();
            h.Press(SDL_SCANCODE_SPACE);
            h.Run(0.2);   // apart from the first move, so this is held fire, not a strafe chord
            for (int s = 0; s < 20; ++s) {
                h.Release(s % 2 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT);
                h.Press(s % 2 ? SDL_SCANCODE_RIGHT : SDL_SCANCODE_LEFT);
                h.Run(1.0);
            }
            const auto pos = InvaderPositions(h.G().GetWorld());
            return std::vector<double>{static_cast<double>(h.G().Score()), static_cast<double>(h.G().Lives()),
                                       static_cast<double>(h.G().Stats().enemiesKilled), static_cast<double>(h.G().Stats().pickupsSpawned),
                                       pos.empty() ? 0.0 : pos[0].x, static_cast<double>(h.G().Stats().livesLost)};
        };
        const auto a = play(7), b = play(7);
        Check(a == b && a[0] > 0.0, "the same seed and the same input give the same game, shot for shot", a[0], b[0]);
    }

    return sitest::Finish("si_flow_test");
}
