#pragma once

// The final boss's brain: phases, telegraphed attacks and their geometry.
// Game-specific and pure (no World, no SDL), so its escape-route guarantees
// can be tested directly.
//
//   Entering    slides in, shielded, no attacks                    (2.4 s)
//   Shielded    shield up, shots deflect. Runs ONE attack:
//                 Telegraph  the warning is drawn, nothing is fired
//                 Firing     the attack itself
//                 Recover    a short breather
//   Vulnerable  shield down, core exposed, takes damage; fires only slow
//               aimed orbs                                          (4.8 s, 3.6 s enraged)
//   ...Shielded and Vulnerable alternate; attacks alternate Fan, Rain, Fan...
//   Defeated    at 0 HP (only reachable from Vulnerable)
// Enraged at half health: more fan volleys and denser rain, a shorter
// vulnerable window - the same escape-route rules.
//
// Attacks and their escape routes:
//   Fan   volleys of orbs spread +-50 degrees from the cannon, with two
//         adjacent angles left out (the gap is drawn green in the telegraph).
//         Alternate volleys shift by half a step; the gaps overlap, so
//         standing in the gap survives every volley.
//   Rain  the field is split into 8 lanes; two adjacent lanes are safe, chosen
//         within reach of where the turret stands when the warning starts.
//         Shots only ever fall fully inside dangerous lanes.

#include "Layout.hpp"

#include <random>
#include <vector>

namespace si {

struct BossTuning {
    int maxHp = 40;
    float enterTime = 2.4f;
    float recoverTime = 0.7f;
    float vulnerableTime = 4.8f;
    float vulnerableTimeEnraged = 3.6f;
    float aimInterval = 1.5f;
    float aimSpeed = 290.0f;

    float fanTelegraph = 1.0f;
    int fanBullets = 9;
    float fanSpreadDeg = 100.0f;
    int fanGap = 2;   // adjacent angles left out
    int fanVolleys = 3;
    int fanVolleysEnraged = 4;
    float fanVolleyGap = 0.5f;
    float fanSpeed = 320.0f;

    float rainTelegraph = 1.2f;
    int rainLanes = 8;
    int rainSafeLanes = 2;
    float rainDuration = 1.4f;
    float rainInterval = 0.085f;
    float rainIntervalEnraged = 0.065f;
    float rainSpeed = 600.0f;
    float rainShotWidth = 9.0f;

    float enragedFraction = 0.5f;
    // A safe window must be reachable within this fraction of the telegraph
    // at the turret's normal speed (no dash needed).
    float reachFactor = 0.8f;
};

enum class BossPhase : uint8_t { Absent, Entering, Shielded, Vulnerable, Defeated };
enum class BossAttack : uint8_t { None, Fan, Rain };
enum class AttackStage : uint8_t { None, Telegraph, Firing, Recover };
enum class BossHit : uint8_t { Ignored, Deflected, Damaged, Killed };

const char *BossPhaseName(BossPhase p);
const char *BossAttackName(BossAttack a);

struct BossShot {
    Vec2 origin;
    Vec2 velocity;
    bool orb = false;   // fan and aimed orbs; false for rain bolts
};

// What the brain needs to know about the world this frame.
struct BossContext {
    Vec2 cannon;   // where fan volleys and aimed orbs leave the boss
    float playerCenterX = 0.0f;
    float playerY = PLAYER_Y;
    float playerSpeed = 480.0f;
    float playerWidth = PLAYER_W;
    float left = FIELD_LEFT;
    float right = FIELD_RIGHT;
    float top = FIELD_TOP;
};

// What changed during the last Update(), for feedback.
struct BossSignals {
    bool attackStarted = false;
    bool shieldDropped = false;
    bool shieldRaised = false;
};

class BossBrain {
public:
    void Reset(const BossTuning &tuning);
    void Begin();   // Absent -> Entering

    // Advances by dt and returns the shots to spawn this frame.
    const std::vector<BossShot> &Update(float dt, const BossContext &ctx, std::mt19937 &rng);
    BossHit TakeHit(int damage);

    BossPhase Phase() const { return phase; }
    BossAttack Attack() const { return attack; }
    AttackStage Stage() const { return stage; }
    float PhaseTime() const { return phaseTime; }
    float StageTime() const { return stageTime; }
    float TelegraphTime() const;
    float StageProgress() const;   // 0..1 through the telegraph
    int Hp() const { return hp; }
    int MaxHp() const { return tuning.maxHp; }
    bool Enraged() const { return enraged; }
    bool Shielded() const { return phase == BossPhase::Entering || phase == BossPhase::Shielded; }
    bool Vulnerable() const { return phase == BossPhase::Vulnerable; }
    bool Defeated() const { return phase == BossPhase::Defeated; }
    const BossSignals &Signals() const { return signals; }
    const BossTuning &Tuning() const { return tuning; }
    int Attacks() const { return attacksStarted; }

    // Fan geometry for the telegraph: the first volley's angles and its gap.
    const std::vector<float> &TelegraphFan() const { return telegraphFan; }
    int FanGapStart() const { return fanGapStart; }
    float FanGapCenterAngle(float offsetSteps) const;
    // Rain geometry for the telegraph.
    int RainSafeStart() const { return safeStart; }
    bool LaneDangerous(int lane) const;

    // --- geometry, exposed for the tests ---------------------------------
    // Angles (radians from straight down, + to the right) of one volley:
    // `count` evenly spread over `spreadDeg`, shifted by `offsetSteps` of a
    // step, with `gapCount` adjacent angles from `gapStart` left out.
    static void FanAngles(int count, float spreadDeg, float offsetSteps, int gapStart, int gapCount,
                          std::vector<float> &out);
    static float LaneWidth(int lanes, float left, float right);
    // A start lane for `safe` adjacent safe lanes that the turret (centre x,
    // width w) can fully reach within `reach`; uniformly among those.
    static int ChooseSafeStart(int lanes, int safe, float playerCenterX, float playerWidth, float reach,
                               float left, float right, std::mt19937 &rng);

private:
    void EnterShielded(const BossContext &ctx, std::mt19937 &rng);
    void EnterVulnerable();
    void EmitFan(int volley, const BossContext &ctx);
    void EmitRain(const BossContext &ctx, std::mt19937 &rng);

    BossTuning tuning;
    BossPhase phase = BossPhase::Absent;
    BossAttack attack = BossAttack::None;
    BossAttack nextAttack = BossAttack::Fan;
    AttackStage stage = AttackStage::None;
    float phaseTime = 0.0f;
    float stageTime = 0.0f;
    float emitTimer = 0.0f;
    float aimTimer = 0.0f;
    int volleysFired = 0;
    int hp = 0;
    bool enraged = false;
    int fanGapStart = 0;
    int safeStart = 0;
    int attacksStarted = 0;
    std::vector<float> telegraphFan;
    std::vector<float> scratch;
    std::vector<BossShot> shots;
    BossSignals signals;
};

} // namespace si
