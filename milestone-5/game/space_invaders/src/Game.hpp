#pragma once

// The whole simulation of one game: no window, no renderer. main.cpp gives it
// the engine's game timeline and calls Update() from Engine::Run; the tests
// give it a Timeline anchored to a counter and a fake keyboard, and step it
// at fixed dts.
//
// What it owns, in the order it is built (and torn down in reverse):
//   World           every GameObject, from a reserved pool (hard limit)
//   EventManager    input: "input" and "sequence" events, on the game timeline
//   EventManager    gameplay: the turret's "death" and "spawn", same timeline
//   InputEvents     the turret's keys -> "input" events (engine)
//   SequenceEvents  double taps -> "sequence" events (engine)
//   ChordEvents     Left+Space / Right+Space -> "chord" events, and every key's
//                   "press" - a chord key's one window late, cancelled if a chord takes it (engine)
//   RespawnEvents   "death" -> "spawn" a second later -> back on its SpawnPoint (engine)
// Two managers because the input one is cleared whenever the input pipeline
// is rebuilt (resume, restart), and a pending respawn must survive that.
// Handlers capture `this` and look objects up by ObjectId every time, so no
// handler ever holds a pointer to a GameObject.

#include "Boss.hpp"
#include "Config.hpp"
#include "Formation.hpp"
#include "GameComponents.hpp"
#include "SpawnBudget.hpp"
#include "Sweep.hpp"
#include "Upgrades.hpp"

#include "engine/EventManager.hpp"
#include "engine/EventSystems.hpp"
#include "engine/Systems.hpp"
#include "engine/Timeline.hpp"
#include "engine/World.hpp"

#include <SDL3/SDL.h>

#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace si {

enum class GameState : uint8_t { Title, WaveIntro, Playing, WaveClear, Victory, Defeat };
const char *StateName(GameState s);

enum class PauseReason : uint8_t { None, Player, Focus };
enum class DefeatReason : uint8_t { None, Lives, Landed };
enum class DashResult : uint8_t { Started, RejectedState, RejectedCooldown, RejectedBlocked };
enum class StrafeResult : uint8_t { Fired, RejectedState, RejectedCooldown, RejectedRoom };

// Counters for the HUD, the tests and the end-of-run log.
struct GameStats {
    int enemiesKilled = 0;
    int shotsFired = 0;
    int shotsRefused = 0;        // a volley the pools could not hold: nothing consumed
    int enemyShotsRefused = 0;
    int effectsSkipped = 0;      // optional effects dropped because their budget was full
    int dashes = 0;
    int dashRejectedState = 0;
    int dashRejectedCooldown = 0;
    int dashRejectedBlocked = 0;
    int strafes = 0;               // strafe-shot chords that fired
    int strafeShots = 0;           // shots they fired (also counted in shotsFired)
    int strafeRejectedState = 0;
    int strafeRejectedCooldown = 0;
    int strafeRejectedRoom = 0;    // the pools could not hold the volley: nothing consumed
    int livesLost = 0;
    int hitsWhileProtected = 0;
    int shieldBlocks = 0;
    int pickupsSpawned = 0;
    int pickupsCollected = 0;
    int pickupsMissed = 0;
    int barrierCellsDestroyed = 0;
    int bossHits = 0;
    int bossDeflects = 0;
    int wavesCleared = 0;
    int restarts = 0;
};

using KeyFn = std::function<bool(SDL_Scancode)>;

class Game {
public:
    // `clock` paces the event timeline and is what pause stops; it must
    // outlive the Game. In the game it is Engine::GetGameTime().
    explicit Game(engine::Timeline &clock, Config config = {});
    ~Game();
    Game(const Game &) = delete;
    Game &operator=(const Game &) = delete;

    // Where the turret's keys come from: empty is the real keyboard
    // (engine::Input); the tests and the autopilot pass their own.
    void SetKeyboard(KeyFn keyboard) { keys = std::move(keyboard); }

    // One frame. `dt` is gameplay seconds (0 while the engine timeline is
    // paused). Does nothing at all while paused.
    void Update(float dt);

    // --- commands: P, R, Space on the title (main.cpp maps the keys) ---------
    void Start();      // from the title: wave 1
    void Restart();    // a whole new game, from wave 1, without the title
    bool TogglePause(PauseReason reason = PauseReason::Player);
    void SetPaused(bool paused, PauseReason reason = PauseReason::Player);

    // --- reading the game ----------------------------------------------------
    GameState State() const { return state; }
    float StateTime() const { return stateTime; }
    int WaveIndex() const { return wave; }
    bool BossWave() const { return Wave(wave).boss; }
    bool Paused() const { return paused; }
    PauseReason GetPauseReason() const { return pauseReason; }
    DefeatReason GetDefeatReason() const { return defeatReason; }
    int Score() const { return score; }
    int Lives() const { return lives; }
    const GameStats &Stats() const { return stats; }
    const Upgrades &GetUpgrades() const { return upgrades; }
    const Config &GetConfig() const { return cfg; }
    const engine::World &GetWorld() const { return world; }
    engine::World &GetWorld() { return world; }
    const SpawnBudget &Budget() const { return budget; }
    const BossBrain &Boss() const { return boss; }
    const engine::EventManager &Events() const { return eventManager; }
    const engine::EventManager &GameEvents() const { return gameEvents; }
    double SimSeconds() const { return simSeconds; }

    engine::ObjectId PlayerId() const { return playerId; }
    engine::ObjectId BossId() const { return bossId; }
    Rect PlayerBox() const;
    bool PlayerDown() const { return wrecked; }
    float Protection() const { return protection; }
    float DashCooldown() const { return dashCooldown; }
    float DashCooldownFraction() const;   // 0 ready .. 1 just used
    bool Dashing() const { return dashRemaining > 0.0f; }
    float FireCooldown() const { return fireCooldown; }
    bool FireArmed() const { return fireArmed; }
    bool ShotQueued() const { return tapBuffer > 0.0f; }   // a Space press waiting to fire
    float StrafeCooldown() const { return strafeCooldown; }
    float StrafeCooldownFraction() const;   // 0 ready .. 1 just used
    // Presses the engine's ChordEvents took back out of the queue because a
    // chord claimed their key (since the input pipeline was last rebuilt).
    size_t ChordPressesCancelled() const { return chords ? chords->Cancelled() : 0; }

    int FormationAlive() const { return formationAlive; }
    int FormationTotal() const { return formationTotal; }
    float FormationSpeedNow() const { return formationSpeed; }
    const FormationMotion &Motion() const { return motion; }
    FormationBounds CurrentBounds() const;
    engine::ObjectId ChargingInvader() const { return chargingId; }

    // Wave/announcement banner.
    const std::string &Banner() const { return banner; }
    const std::string &BannerSub() const { return bannerSub; }

    // --- scenario hooks for the tests and --wave ------------------------------
    void DebugStartWave(int index);   // a fresh game, straight into that wave's intro
    engine::ObjectId DebugSpawnProjectile(Team team, Vec2 center, Vec2 velocity, int damage = 1);
    engine::ObjectId DebugSpawnPickup(PickupKind kind, Vec2 center);
    engine::ObjectId DebugSpawnInvader(EnemyType type, float x, float y, int column, int row);
    void DebugKillAllInvaders(bool award);
    void DebugShiftFormation(float dx, float dy);
    void DebugSetPlayerX(float x);
    void DebugSetLives(int n) { lives = n; }
    int DebugExplosion(Vec2 center, int sparks);   // returns how many effects it made
    DashResult RequestDash(int direction);         // what a recognised double tap calls
    StrafeResult RequestStrafe(int direction);     // what a recognised strafe chord calls

private:
    // input
    void ResetInputPipeline();
    void OnInput(const engine::Event &e);
    void OnSequence(const engine::Event &e);
    void OnSpawn(const engine::Event &e);
    void OnPress(const engine::Event &e);
    void OnChord(const engine::Event &e);
    void QueueShot();

    // lifecycle
    void NewGame(int firstWave);
    void DestroyEverything();
    void BuildWave(int index);
    void BuildFormation(const WaveSpec &spec);
    engine::ObjectId SpawnInvader(EnemyType type, float x, float y, int column, int row);
    void BuildBarriers();
    void BuildBoss();
    void SpawnPlayer();
    void ClearCombatObjects(bool includeEffects);
    void EnterPlaying();
    void EnterWaveClear();
    void EnterVictory();
    void EnterDefeat(DefeatReason reason);

    // per frame
    void StepWorld(float dt, bool combat);
    void TickTimers(float dt, bool combat);
    void RecordPrevious();
    void DrivePlayer(float dt);
    void ClampPlayer();
    void UpdatePlayerVisual();
    void MarchFormation(float dt);
    void FormationFire(float dt);
    void StepBoss(float dt);
    void TryFire(float dt, bool combat);
    void ResolveProjectiles();
    void BuildTargets();
    void ApplyHit(const Target &target, const Projectile &shot, Vec2 impact);
    void DamageInvader(engine::GameObject &object, int damage, Vec2 impact);
    void DamageBarrier(engine::GameObject &object, int damage, Vec2 impact);
    void HitPlayer(Vec2 impact);
    void FormationVsBarriers();
    void CollectPickups();
    void StepEffects(float dt);
    void Cleanup();
    void CheckFormationEnd();
    void FlushWorld();

    // objects
    engine::GameObject *Spawn(Category category, const char *kind);
    void Kill(engine::GameObject &object);
    engine::ObjectId SpawnShot(Team team, Vec2 center, Vec2 velocity, Vec2 size, int damage, bool formation,
                               bool orb);
    // Fires `count` (at most 3) player shots at `angles` (radians from straight
    // up), all or none: false, with nothing made, when they do not all fit.
    bool SpawnVolley(Vec2 muzzle, const float *angles, int count, float width, SDL_Color color);
    bool SpawnPlayerVolley();
    bool SpawnStrafeVolley(int direction);
    void SpawnPickup(PickupKind kind, Vec2 center);
    void MaybeDropPickup(Vec2 center, float chance);
    bool SpawnEffect(Vec2 center, Vec2 size, Vec2 velocity, SDL_Color color, float life, float grow = 0.0f,
                     int layer = 6);
    int Burst(Vec2 center, SDL_Color color, int sparks, float speed, float life);
    void GatherMembers();
    bool PlayerControllable() const;
    bool PlayerHittable() const;
    float Random01();     // gameplay: firing, drops, boss choices
    float FxRandom();     // cosmetic only, so effects never change gameplay

    engine::Timeline &clock;
    Config cfg;
    engine::World world;
    engine::EventManager eventManager;
    std::unique_ptr<engine::InputEvents> input;
    std::unique_ptr<engine::SequenceEvents> sequences;
    std::unique_ptr<engine::ChordEvents> chords;
    engine::EventManager::HandlerId inputHandler = 0;
    engine::EventManager::HandlerId sequenceHandler = 0;
    engine::EventManager::HandlerId pressHandler = 0;
    engine::EventManager::HandlerId chordHandler = 0;
    engine::EventManager gameEvents;
    std::unique_ptr<engine::RespawnEvents> respawns;
    engine::EventManager::HandlerId spawnHandler = 0;
    engine::TriggerTracker triggers;
    SpawnBudget budget;
    std::mt19937 rng;
    std::mt19937 fxRng;
    KeyFn keys;
    bool handling = false;   // inside eventManager.Handle(): never rebuild the input pipeline here

    GameState state = GameState::Title;
    float stateTime = 0.0f;
    int wave = 0;
    bool paused = false;
    PauseReason pauseReason = PauseReason::None;
    DefeatReason defeatReason = DefeatReason::None;
    bool pendingStart = false;
    double simSeconds = 0.0;
    int score = 0;
    int lives = 0;
    GameStats stats;
    std::string banner;
    std::string bannerSub;

    // turret
    engine::ObjectId playerId = engine::NO_OBJECT;
    engine::ObjectId ringId = engine::NO_OBJECT;
    engine::ObjectId spawnPointId = engine::NO_OBJECT;
    Rect playerPrev;
    float fireCooldown = 0.0f;
    bool fireArmed = false;     // the fire key's press arrived and it is still held: auto-repeat
    float tapBuffer = 0.0f;     // > 0: a press is waiting to fire (even if the key was let go)
    float strafeCooldown = 0.0f;
    float dashCooldown = 0.0f;
    float dashRemaining = 0.0f;
    float dashSpeed = 0.0f;
    int dashDir = 0;
    float protection = 0.0f;
    bool wrecked = false;   // hit, waiting for the engine's spawn event
    Upgrades upgrades;
    DropGate drops;

    // formation
    FormationMotion motion;
    int formationTotal = 0;
    int formationAlive = 0;
    float formationSpeed = 0.0f;
    float enemyFireTimer = 0.0f;
    engine::ObjectId chargingId = engine::NO_OBJECT;
    std::vector<FormationMember> members;   // scratch, reserved once
    std::vector<Target> targets;            // scratch, reserved once
    std::vector<const engine::Transform *> invaderBoxes;   // scratch, reserved once

    // boss
    BossBrain boss;
    engine::ObjectId bossId = engine::NO_OBJECT;
    engine::ObjectId bossShieldId = engine::NO_OBJECT;
    double bossClock = 0.0;
    float bossFlash = 0.0f;
    float bossBurstTimer = 0.0f;
};

} // namespace si
