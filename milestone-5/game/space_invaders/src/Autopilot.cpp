#include "Autopilot.hpp"

#include "engine/Components.hpp"
#include "engine/GameKit.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace si {

using engine::GameObject;
using engine::RigidBody;
using engine::Transform;

bool Autopilot::IsDown(SDL_Scancode key) const {
    if (key == SDL_SCANCODE_LEFT) return left;
    if (key == SDL_SCANCODE_RIGHT) return right;
    if (key == SDL_SCANCODE_SPACE) return fire;
    return false;
}

void Autopilot::StartTap(int direction) {
    tapDir = direction;
    tapFrames = 4;
    ++taps;
}

void Autopilot::StartStrafe(int direction) {
    strafeDir = direction;
    strafeFrames = 2;
    ++strafes;
}

void Autopilot::Think(const Game &game, double realSeconds) {
    if (game.Paused()) return;   // hold whatever it held; the game ignores it until resumed

    // The title: tap Space to start, like a person would.
    if (game.State() == GameState::Title) {
        left = right = false;
        fire = realSeconds > 1.6 && !fire;
        return;
    }
    if (game.State() == GameState::Victory || game.State() == GameState::Defeat) {
        left = right = fire = false;
        return;
    }

    // A double tap in progress: release, press, release, press - one frame each.
    if (tapFrames > 0) {
        const int stage = 4 - tapFrames;
        const bool down = stage == 1 || stage == 3;
        left = tapDir < 0 && down;
        right = tapDir > 0 && down;
        --tapFrames;
        return;
    }
    // A strafe chord in progress: everything up for a frame, then the
    // direction and fire down on the same frame (well inside the window).
    if (strafeFrames > 0) {
        const bool together = strafeFrames == 1;
        left = together && strafeDir < 0;
        right = together && strafeDir > 0;
        fire = together;
        --strafeFrames;
        return;
    }
    left = right = false;
    if (passive) {
        fire = false;
        return;
    }

    const Rect me = game.PlayerBox();
    const float px = me.Center().x;
    const engine::World &world = game.GetWorld();

    // Firing needs a fresh press after a pause or a restart: if the game is
    // not taking our held key, let go for a frame.
    if (!game.FireArmed() && !game.ShotQueued() && fire && realSeconds - lastFireToggle > 0.3) {
        fire = false;
        lastFireToggle = realSeconds;
    } else if (!fire) {
        fire = true;
        lastFireToggle = realSeconds;
    }

    // 1. The nearest hostile shot that will cross the turret's row near it.
    float threatT = 1e9f, threatX = 0.0f;
    world.Each<Transform, RigidBody, Projectile>([&](const GameObject &, const Transform &t, const RigidBody &b,
                                                     const Projectile &p) {
        if (p.team != Team::Enemy || b.velocity.y <= 0.0f || p.spent) return;
        const float tt = (PLAYER_Y - t.Bottom()) / b.velocity.y;
        if (tt < -0.05f || tt > 0.85f) return;
        const float predicted = t.Center().x + b.velocity.x * std::max(0.0f, tt);
        if (std::fabs(predicted - px) < me.w * 0.5f + t.size.x * 0.5f + 16.0f && tt < threatT) {
            threatT = tt;
            threatX = predicted;
        }
    });

    // 2. Where to stand: a boss telegraph's escape route first.
    bool forced = false;
    float target = px;
    float strafeAt = 0.0f;   // an exposed invader off to one side, in the strafe volley's reach
    const BossBrain &boss = game.Boss();
    if (game.BossWave() && boss.Phase() == BossPhase::Shielded &&
        (boss.Stage() == AttackStage::Telegraph || boss.Stage() == AttackStage::Firing)) {
        const BossTuning &tune = boss.Tuning();
        if (boss.Attack() == BossAttack::Rain) {
            const float laneW = BossBrain::LaneWidth(tune.rainLanes, FIELD_LEFT, FIELD_RIGHT);
            target = FIELD_LEFT + (static_cast<float>(boss.RainSafeStart()) + tune.rainSafeLanes * 0.5f) * laneW;
            forced = true;
        } else if (const GameObject *b = world.Find(game.BossId())) {
            const Transform &t = *b->Get<Transform>();
            const float angle = boss.FanGapCenterAngle(0.25f);
            target = t.Center().x + std::tan(angle) * (PLAYER_Y - t.Bottom());
            target = std::clamp(target, FIELD_LEFT + me.w, FIELD_RIGHT - me.w);
            forced = true;
        }
    }
    if (!forced) {
        // A falling pickup within reach, else the exposed invader nearest in x,
        // else (boss) under the boss when its core is open.
        float best = 1e9f;
        world.Each<Transform, Pickup>([&](const GameObject &, const Transform &t, const Pickup &) {
            if (t.Top() < 520.0f) return;
            const float d = std::fabs(t.Center().x - px);
            if (d < best && d < 500.0f) {
                best = d;
                target = t.Center().x;
            }
        });
        if (best > 1e8f) {
            std::map<int, std::pair<float, float>> lowest;   // column -> (bottom, x)
            world.Each<Transform, Invader>([&](const GameObject &, const Transform &t, const Invader &inv) {
                if (inv.dead) return;
                auto it = lowest.find(inv.column);
                if (it == lowest.end() || t.Bottom() > it->second.first) lowest[inv.column] = {t.Bottom(), t.Center().x};
            });
            for (const auto &entry : lowest) {
                const float off = entry.second.second - px;
                if (std::fabs(off) > 150.0f && std::fabs(off) < 400.0f && (strafeAt == 0.0f || std::fabs(off) < std::fabs(strafeAt))) {
                    strafeAt = off;
                }
                const float d = std::fabs(entry.second.second - px);
                if (d < best) {
                    best = d;
                    target = entry.second.second;
                }
            }
            if (best > 1e8f) {
                if (const GameObject *b = world.Find(game.BossId())) {
                    // Lead the patrolling boss by a shot's flight time.
                    const Transform &bt = *b->Get<Transform>();
                    const double now = game.SimSeconds();
                    if (lastBossTime >= 0.0 && now > lastBossTime) {
                        bossVx = 0.8f * bossVx + 0.2f * (bt.Center().x - lastBossX) / static_cast<float>(now - lastBossTime);
                    }
                    lastBossX = bt.Center().x;
                    lastBossTime = now;
                    const float flight = (PLAYER_Y - bt.Bottom()) / game.GetConfig().shotSpeed;
                    target = std::clamp(bt.Center().x + bossVx * flight, FIELD_LEFT + me.w, FIELD_RIGHT - me.w);
                }
            }
        }
    }

    // 3. Move: dodge first unless a telegraph decides, dash when it matters.
    // A telegraphed escape route is safe by construction: go there and ignore
    // the attack's own shots on the way.
    int dir = 0;
    // While the core is exposed, only an imminent shot is worth leaving the firing line for.
    const float horizon = boss.Vulnerable() ? 0.45f : 0.85f;
    if (threatT < horizon && !forced) {
        dir = threatX > px ? -1 : 1;
        if (px - FIELD_LEFT < 160.0f) dir = 1;
        if (FIELD_RIGHT - px < 160.0f) dir = -1;
        if (threatT < 0.3f && game.DashCooldown() <= 0.0f && !game.Dashing()) {
            StartTap(dir);
            return;
        }
    } else {
        // Hysteresis: start for more than 28 px, stop within 6 px, so the
        // keys are not re-pressed every few frames (which would read as
        // double taps).
        const float d = target - px;
        if (!forced && strafeAt != 0.0f && game.State() == GameState::Playing && game.StrafeCooldown() <= 0.0f &&
            realSeconds - lastStrafe > 2.5) {
            lastStrafe = realSeconds;
            StartStrafe(strafeAt > 0.0f ? 1 : -1);
            return;
        }
        if (steer != 0 && (std::fabs(d) < 6.0f || (d > 0.0f) != (steer > 0))) steer = 0;
        if (steer == 0 && std::fabs(d) > 28.0f) steer = d > 0.0f ? 1 : -1;
        dir = steer;
        if (forced && std::fabs(d) > 300.0f && game.DashCooldown() <= 0.0f && !game.Dashing()) {
            StartTap(d > 0.0f ? 1 : -1);
            return;
        }
    }
    if (dir != steer) steer = 0;   // a dodge overrides steering
    left = dir < 0;
    right = dir > 0;
}

// --- the screenshot script ------------------------------------------------------

void DemoScript::Want(const std::string &name) {
    if (!shots || !pending.empty() || taken.count(name)) return;
    pending = name;
}

void DemoScript::BeforeUpdate(Game &game, double realSeconds) {
    const GameState st = game.State();
    const int w = game.WaveIndex();
    const float t = game.StateTime();

    if (st == GameState::Title && realSeconds > 1.0) Want("01_title");
    if (st == GameState::WaveIntro && w == 0 && t > 1.0f) Want("02_wave1_intro");
    if (st == GameState::Playing && w == 0 && t > 7.0f) Want("03_wave1_combat");

    // A dash: three frames after it starts, so its afterimages show.
    if (game.Stats().dashes > lastDashes && dashFrames < 0 && !taken.count("04_dash")) dashFrames = 3;
    lastDashes = game.Stats().dashes;
    if (dashFrames >= 0 && dashFrames-- == 0) Want("04_dash");
    if (game.Stats().strafes > lastStrafes && strafeFrames < 0 && !taken.count("04b_strafe")) strafeFrames = 4;
    lastStrafes = game.Stats().strafes;
    if (strafeFrames >= 0 && strafeFrames-- == 0) Want("04b_strafe");

    // Pause once in wave 1 (P, as a command), screenshot it, resume a second later.
    if (!pausedOnce && st == GameState::Playing && w == 0 && t > 12.0f && !game.Paused()) {
        game.TogglePause(PauseReason::Player);
        pausedOnce = true;
        pausedAt = realSeconds;
    }
    if (game.Paused() && pausedAt >= 0.0) {
        Want("05_pause");
        if (realSeconds - pausedAt > 1.0 && taken.count("05_pause")) {
            game.TogglePause(PauseReason::Player);
            pausedAt = -1.0;
        }
    }

    const Upgrades &up = game.GetUpgrades();
    if (up.RapidActive() || up.SpreadActive() || up.shield > 0) Want("06_upgrade");
    // A Lancer glowing just before it fires, in wave 2, once the glow has built up.
    if (st == GameState::Playing && w == 1 && t > 3.0f) {
        const GameObject *o = game.GetWorld().Find(game.ChargingInvader());
        const Invader *inv = o ? o->Get<Invader>() : nullptr;
        if (inv && inv->type == EnemyType::Lancer && inv->charge >= 0.0f &&
            inv->charge < 0.5f * game.GetConfig().chargeTime) {
            Want("06b_lancer_charge");
        }
    }
    if (st == GameState::WaveClear && t > 0.6f) Want("07_wave_clear");
    if (st == GameState::Playing && w == 1 && t > 5.0f) Want("08_wave2");
    if (st == GameState::Playing && w == 2 && t > 5.0f) Want("09_wave3");
    if (st == GameState::WaveIntro && w == 3 && t > 1.0f) Want("10_boss_intro");
    const BossBrain &boss = game.Boss();
    if (game.BossWave() && boss.Stage() == AttackStage::Telegraph && boss.StageProgress() > 0.6f) {
        Want(boss.Attack() == BossAttack::Fan ? "11_boss_fan_telegraph" : "12_boss_rain_telegraph");
    }
    if (game.BossWave() && boss.Vulnerable() && boss.PhaseTime() > 1.2f) Want("13_boss_vulnerable");
    if ((st == GameState::Victory || st == GameState::Defeat) && t > 1.2f) {
        Want(st == GameState::Victory ? "14_victory" : "14_defeat");
        if (endAt < 0.0) endAt = realSeconds;
    }
    if (endAt >= 0.0 && realSeconds - endAt > 2.0) finished = true;
}

void DemoScript::AfterDraw(SDL_Renderer *renderer) {
    if (pending.empty()) return;
    if (engine::kit::SaveShot(renderer, prefix + pending)) taken.insert(pending);
    else taken.insert(pending);   // do not retry every frame; the log says it failed
    pending.clear();
}

} // namespace si
