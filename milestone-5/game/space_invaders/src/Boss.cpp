#include "Boss.hpp"

#include <algorithm>
#include <cmath>

namespace si {

namespace {
constexpr float DEG = 3.14159265358979f / 180.0f;
}

const char *BossPhaseName(BossPhase p) {
    switch (p) {
    case BossPhase::Absent: return "absent";
    case BossPhase::Entering: return "entering";
    case BossPhase::Shielded: return "shielded";
    case BossPhase::Vulnerable: return "vulnerable";
    case BossPhase::Defeated: return "defeated";
    }
    return "?";
}

const char *BossAttackName(BossAttack a) {
    switch (a) {
    case BossAttack::None: return "none";
    case BossAttack::Fan: return "fan volley";
    case BossAttack::Rain: return "rain lanes";
    }
    return "?";
}

void BossBrain::Reset(const BossTuning &t) {
    tuning = t;
    phase = BossPhase::Absent;
    attack = BossAttack::None;
    nextAttack = BossAttack::Fan;
    stage = AttackStage::None;
    phaseTime = stageTime = emitTimer = aimTimer = 0.0f;
    volleysFired = 0;
    hp = t.maxHp;
    enraged = false;
    fanGapStart = 0;
    safeStart = 0;
    attacksStarted = 0;
    telegraphFan.clear();
    shots.clear();
    signals = {};
    shots.reserve(64);
    scratch.reserve(16);
    telegraphFan.reserve(16);
}

void BossBrain::Begin() {
    phase = BossPhase::Entering;
    phaseTime = 0.0f;
}

float BossBrain::TelegraphTime() const {
    return attack == BossAttack::Rain ? tuning.rainTelegraph : tuning.fanTelegraph;
}

float BossBrain::StageProgress() const {
    if (stage != AttackStage::Telegraph) return stage == AttackStage::None ? 0.0f : 1.0f;
    const float t = TelegraphTime();
    return t > 0.0f ? std::min(1.0f, stageTime / t) : 1.0f;
}

bool BossBrain::LaneDangerous(int lane) const {
    return lane < safeStart || lane >= safeStart + tuning.rainSafeLanes;
}

float BossBrain::FanGapCenterAngle(float offsetSteps) const {
    const int n = std::max(2, tuning.fanBullets);
    const float spread = tuning.fanSpreadDeg * DEG;
    const float step = spread / static_cast<float>(n - 1);
    const float center = static_cast<float>(fanGapStart) + (static_cast<float>(tuning.fanGap) - 1.0f) * 0.5f;
    return -spread * 0.5f + (center + offsetSteps) * step;
}

void BossBrain::FanAngles(int count, float spreadDeg, float offsetSteps, int gapStart, int gapCount,
                          std::vector<float> &out) {
    out.clear();
    if (count < 2) return;
    const float spread = spreadDeg * DEG;
    const float step = spread / static_cast<float>(count - 1);
    for (int i = 0; i < count; ++i) {
        if (i >= gapStart && i < gapStart + gapCount) continue;
        out.push_back(-spread * 0.5f + (static_cast<float>(i) + offsetSteps) * step);
    }
}

float BossBrain::LaneWidth(int lanes, float left, float right) {
    return lanes > 0 ? (right - left) / static_cast<float>(lanes) : (right - left);
}

int BossBrain::ChooseSafeStart(int lanes, int safe, float playerCenterX, float playerWidth, float reach, float left,
                               float right, std::mt19937 &rng) {
    safe = std::clamp(safe, 1, std::max(1, lanes));
    const float laneW = LaneWidth(lanes, left, right);
    int reachable[32];
    int count = 0;
    int nearest = 0;
    float nearestDistance = 1e30f;
    for (int s = 0; s + safe <= lanes && s < 32; ++s) {
        // Where the turret's centre may stand to be fully inside the window.
        const float lo = left + static_cast<float>(s) * laneW + playerWidth * 0.5f;
        const float hi = left + static_cast<float>(s + safe) * laneW - playerWidth * 0.5f;
        const float distance = playerCenterX < lo ? lo - playerCenterX : (playerCenterX > hi ? playerCenterX - hi : 0.0f);
        if (distance <= reach) reachable[count++] = s;
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearest = s;
        }
    }
    if (count == 0) return nearest;   // never with sane tuning; still the kindest choice
    std::uniform_int_distribution<int> pick(0, count - 1);
    return reachable[pick(rng)];
}

void BossBrain::EnterShielded(const BossContext &ctx, std::mt19937 &rng) {
    const bool fromVulnerable = phase == BossPhase::Vulnerable;
    phase = BossPhase::Shielded;
    phaseTime = 0.0f;
    signals.shieldRaised = fromVulnerable;
    signals.attackStarted = true;
    ++attacksStarted;

    attack = nextAttack;
    nextAttack = attack == BossAttack::Fan ? BossAttack::Rain : BossAttack::Fan;
    stage = AttackStage::Telegraph;
    stageTime = 0.0f;
    volleysFired = 0;
    emitTimer = 0.0f;

    if (attack == BossAttack::Fan) {
        // The gap is never at the outermost angles, so it is a real lane
        // through the volley rather than the open sky beside it.
        const int maxStart = std::max(1, tuning.fanBullets - tuning.fanGap - 1);
        std::uniform_int_distribution<int> pick(1, maxStart);
        fanGapStart = pick(rng);
        FanAngles(tuning.fanBullets, tuning.fanSpreadDeg, 0.0f, fanGapStart, tuning.fanGap, telegraphFan);
    } else {
        const float reach = ctx.playerSpeed * tuning.rainTelegraph * tuning.reachFactor;
        safeStart = ChooseSafeStart(tuning.rainLanes, tuning.rainSafeLanes, ctx.playerCenterX, ctx.playerWidth, reach,
                                    ctx.left, ctx.right, rng);
    }
}

void BossBrain::EnterVulnerable() {
    phase = BossPhase::Vulnerable;
    phaseTime = 0.0f;
    attack = BossAttack::None;
    stage = AttackStage::None;
    stageTime = 0.0f;
    aimTimer = tuning.aimInterval * 0.6f;
    signals.shieldDropped = true;
}

void BossBrain::EmitFan(int volley, const BossContext &ctx) {
    const float offset = (volley % 2 == 1) ? 0.5f : 0.0f;
    FanAngles(tuning.fanBullets, tuning.fanSpreadDeg, offset, fanGapStart, tuning.fanGap, scratch);
    const float speed = tuning.fanSpeed * (enraged ? 1.12f : 1.0f);
    for (float a : scratch) shots.push_back(BossShot{ctx.cannon, {std::sin(a) * speed, std::cos(a) * speed}, true});
}

void BossBrain::EmitRain(const BossContext &ctx, std::mt19937 &rng) {
    int danger[32];
    int count = 0;
    for (int lane = 0; lane < tuning.rainLanes && lane < 32; ++lane) {
        if (LaneDangerous(lane)) danger[count++] = lane;
    }
    if (count == 0) return;
    std::uniform_int_distribution<int> pickLane(0, count - 1);
    const int lane = danger[pickLane(rng)];
    const float laneW = LaneWidth(tuning.rainLanes, ctx.left, ctx.right);
    // Fully inside the lane, with a margin, so a bolt never grazes a safe lane.
    const float margin = tuning.rainShotWidth * 0.5f + 4.0f;
    const float lo = ctx.left + static_cast<float>(lane) * laneW + margin;
    const float hi = ctx.left + static_cast<float>(lane + 1) * laneW - margin;
    std::uniform_real_distribution<float> pickX(lo, hi);
    shots.push_back(BossShot{{pickX(rng), ctx.top + 6.0f}, {0.0f, tuning.rainSpeed}, false});
}

const std::vector<BossShot> &BossBrain::Update(float dt, const BossContext &ctx, std::mt19937 &rng) {
    shots.clear();
    signals = {};
    if (phase == BossPhase::Absent || phase == BossPhase::Defeated || dt <= 0.0f) {
        if (phase == BossPhase::Defeated && dt > 0.0f) phaseTime += dt;
        return shots;
    }
    phaseTime += dt;

    switch (phase) {
    case BossPhase::Entering:
        if (phaseTime >= tuning.enterTime) EnterShielded(ctx, rng);
        break;

    case BossPhase::Shielded:
        stageTime += dt;
        if (stage == AttackStage::Telegraph) {
            if (stageTime >= TelegraphTime()) {
                stage = AttackStage::Firing;
                stageTime = 0.0f;
                emitTimer = 0.0f;   // the first volley or bolt leaves right as the warning ends
                volleysFired = 0;
            }
        }
        if (stage == AttackStage::Firing) {
            // emitTimer is the time until the next volley/bolt; it starts at 0,
            // so the first leaves on the frame the warning ends.
            if (attack == BossAttack::Fan) {
                const int volleys = enraged ? tuning.fanVolleysEnraged : tuning.fanVolleys;
                while (emitTimer <= 0.0f && volleysFired < volleys) {
                    EmitFan(volleysFired++, ctx);
                    emitTimer += tuning.fanVolleyGap;
                }
                emitTimer -= dt;
                if (volleysFired >= volleys) {
                    stage = AttackStage::Recover;
                    stageTime = 0.0f;
                }
            } else {
                const float interval = enraged ? tuning.rainIntervalEnraged : tuning.rainInterval;
                while (emitTimer <= 0.0f && stageTime < tuning.rainDuration) {
                    EmitRain(ctx, rng);
                    emitTimer += interval;
                }
                emitTimer -= dt;
                if (stageTime >= tuning.rainDuration) {
                    stage = AttackStage::Recover;
                    stageTime = 0.0f;
                }
            }
        } else if (stage == AttackStage::Recover) {
            if (stageTime >= tuning.recoverTime) EnterVulnerable();
        }
        break;

    case BossPhase::Vulnerable: {
        aimTimer -= dt;
        if (aimTimer <= 0.0f) {
            aimTimer += tuning.aimInterval;
            const float dx = ctx.playerCenterX - ctx.cannon.x;
            const float dy = std::max(1.0f, ctx.playerY - ctx.cannon.y);
            const float len = std::sqrt(dx * dx + dy * dy);
            shots.push_back(BossShot{ctx.cannon, {dx / len * tuning.aimSpeed, dy / len * tuning.aimSpeed}, true});
        }
        const float window = enraged ? tuning.vulnerableTimeEnraged : tuning.vulnerableTime;
        if (phaseTime >= window) EnterShielded(ctx, rng);
        break;
    }

    case BossPhase::Absent:
    case BossPhase::Defeated:
        break;
    }
    return shots;
}

BossHit BossBrain::TakeHit(int damage) {
    if (phase == BossPhase::Absent || phase == BossPhase::Defeated) return BossHit::Ignored;
    if (phase != BossPhase::Vulnerable) return BossHit::Deflected;
    hp = std::max(0, hp - std::max(1, damage));
    if (!enraged && static_cast<float>(hp) <= static_cast<float>(tuning.maxHp) * tuning.enragedFraction) enraged = true;
    if (hp == 0) {
        phase = BossPhase::Defeated;
        phaseTime = 0.0f;
        attack = BossAttack::None;
        stage = AttackStage::None;
        return BossHit::Killed;
    }
    return BossHit::Damaged;
}

} // namespace si
