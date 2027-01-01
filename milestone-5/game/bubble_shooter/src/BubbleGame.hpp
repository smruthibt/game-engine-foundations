#pragma once

// Bubble Shooter's rules and state, with no window: the game the tests play.
//
// Engine pieces it is built from:
//   engine::World x2         the board (bubbles, projectile, launcher, walls)
//                            and the effects (pops, shards, falling bubbles),
//                            each with a hard-limited GameObject pool
//   engine::ReservePool<T>   every component type it makes, pooled
//   engine::EventManager     stamped by the game's Timeline; handles input
//   engine::InputEvents      keyboard -> "input" events (held aim keys)
//   engine::ChordEvents      LEFT+RIGHT -> "chord" (precision mode), with
//                            presses on: SPACE/P/R/ESC act on "press" events
//   engine::Timeline         pause = pausing the game timeline the engine
//                            reads its frame delta from
//   engine::systems::StepPhysics   gravity on the effects World
//
// The game itself adds the hex grid, swept circle shots, attachment,
// matching, ceiling connectivity, special bubbles, scoring and the level.

#include "Board.hpp"
#include "ShotPhysics.hpp"

#include "engine/EventManager.hpp"
#include "engine/EventSystems.hpp"
#include "engine/Timeline.hpp"
#include "engine/World.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace bubble {

// Intro: the rules card before the first shot (nothing runs; SPACE starts).
enum class Phase { Intro, Playing, Won, Lost };
enum class PrecisionState { Ready, Active, Cooldown };

// InputState button bits. Aim and fire reuse the engine's own; the menu
// keys get bits of their own above the engine's.
namespace button {
constexpr uint32_t AimLeft = engine::InputState::Left;
constexpr uint32_t AimRight = engine::InputState::Right;
constexpr uint32_t Fire = engine::InputState::Action;
constexpr uint32_t Pause = 1u << 8;
constexpr uint32_t Restart = 1u << 9;
constexpr uint32_t Quit = 1u << 10;
constexpr uint32_t Stats = 1u << 11;
} // namespace button

// LEFT/RIGHT aim, SPACE fires, P pauses, R restarts, ESC quits, TAB shows the pool stats.
std::vector<engine::KeyBinding> GameKeyBindings();
constexpr const char *PRECISION_CHORD = "precision";

// Reserves the engine component pools this game uses, once per process.
// Later calls do nothing: pools are never swapped while components are alive.
bool ReserveComponentPools();

struct GameConfig {
    uint32_t seed = 581;
    // Empty: the default level (a fixed template, colours from `seed`).
    // Otherwise a predefined board (Board::Load's format) - tests and demos.
    std::vector<std::string> layout;
    std::size_t boardObjectCapacity = BOARD_OBJECT_CAPACITY;
    std::size_t fxObjectCapacity = FX_OBJECT_CAPACITY;
    float descentPeriod = DESCENT_PERIOD;
    float descentPeriodStep = DESCENT_PERIOD_STEP;
    float descentPeriodMin = DESCENT_PERIOD_MIN;
    bool effects = true;
    // What one tic of the clock is worth, for a clock that cannot say (one
    // anchored to a counter, as the tests use). 0: ask the clock.
    double secondsPerTic = 0.0;
    // Open on the rules card (Phase::Intro) until SPACE. The real game does;
    // tests and scripted runs start straight in play unless they ask.
    bool showIntro = false;
};

// What the last resolved shot did.
struct ShotReport {
    int serial = 0;
    bool bombShot = false;
    bool fizzled = false;      // no legal cell: removed without attaching
    bool directBomb = false;   // touched a bomb
    bool directArmor = false;  // touched an armored bubble
    Cell attached;             // where it came to rest; a bomb shot's blast centre; invalid if it fizzled
    engine::Vec2 where;
    int popped = 0;     // matched group
    int blasted = 0;    // removed by bomb blasts (not counted as popped)
    int bombs = 0;      // bombs that exploded
    int cracked = 0;    // armored bubbles that lost armor but survived
    int shattered = 0;  // armored bubbles broken
    int dropped = 0;    // cut off from the ceiling
    int basePoints = 0;
    int multiplier = 0;
    int points = 0;     // basePoints * multiplier
    int Removed() const { return popped + blasted + shattered + dropped; }
};

// The score and combo rule (README, "Scoring and combo"). A shot that removes
// at least one bubble - popped, blasted, broken or dropped - extends the combo
// by one; any other resolved shot resets it to 0. The shot's points are its
// base points times min(combo, COMBO_MULTIPLIER_CAP), using the combo after
// this shot. Fills basePoints, multiplier and points.
void ScoreShot(ShotReport &report, int &combo);

// A short floating message: "+60 x2", "CRACK", "MISS".
struct Feedback {
    char text[48] = {};
    engine::Vec2 position;
    SDL_Color color{255, 255, 255, 255};
    float age = 0.0f;
    float life = 0.0f;
};

struct Guide {
    std::vector<engine::Vec2> path;   // the start, each reflection, the end
    SweepResult sweep;
    std::optional<Cell> landing;      // precision mode only
    bool extended = false;
};

class BubbleGame {
public:
    BubbleGame(engine::Timeline &clock, GameConfig config = {});
    BubbleGame(const BubbleGame &) = delete;
    BubbleGame &operator=(const BubbleGame &) = delete;

    // One frame, the way the real game runs it: read the keys into input
    // events (`isDown` replaces the keyboard: tests, the demo script), handle
    // them twice (input, then the chord/press events their handlers raise),
    // apply what they asked for, advance the simulation by `dt` - zero while
    // paused - and flush both Worlds' deferred destruction.
    void Frame(float dt, const std::function<bool(SDL_Scancode)> &isDown = {});

    // --- actions (what the press/chord events call; tests may call them) ---
    bool StartFromIntro();          // leave the rules card; false if it is not showing
    bool Fire();                    // false: not now, or the object pool is full
    bool TogglePause();             // false: not while the game is over
    void PauseForFocusLoss();
    void Restart();
    bool TryActivatePrecision();    // false: rejected, nothing consumed
    void SetAim(float radians);
    void Simulate(float dt);        // the simulation half of Frame()

    // --- state ---
    Phase GetPhase() const { return phase; }
    bool Paused() const { return clock.IsPaused(); }
    bool QuitRequested() const { return quitRequested; }
    bool ShowStats() const { return showStats; }   // TAB: the pool readout on the HUD
    int Score() const { return score; }
    int Combo() const { return combo; }
    int BestCombo() const { return bestCombo; }
    int ComboMultiplier() const;
    int ShotsFired() const { return shotsFired; }
    ShotType Current() const { return current; }
    ShotType Next() const { return next; }
    bool ShotInFlight() const { return projectileId != engine::NO_OBJECT; }
    const ShotReport &LastShot() const { return lastShot; }
    float Aim() const;
    float DescentRemaining() const { return descentTimer; }
    float DescentPeriodNow() const { return descentPeriod; }
    float DescentRate() const;
    int Descents() const { return descents; }
    float RowsToDanger() const;
    PrecisionState Precision() const { return precision; }
    float PrecisionRemaining() const { return precisionRemaining; }
    float PrecisionCooldown() const { return precisionCooldown; }
    int PrecisionActivations() const { return precisionActivations; }
    int PrecisionRejections() const { return precisionRejections; }
    bool ChordLockedOut() const { return chordLockout; }
    int Restarts() const { return restarts; }
    int FireRefusals() const { return fireRefused; }
    int EffectsSkipped() const { return fxSkipped; }
    bool LevelBuilt() const { return levelBuilt; }
    const std::array<Feedback, 10> &Messages() const { return feedback; }
    const std::string &Status() const { return status; }

    Guide ComputeGuide() const;
    const Layout &GetLayout() const { return layout; }
    const Board &GetBoard() const { return board; }
    Board &GetBoard() { return board; }
    engine::World &BoardWorld() { return world; }
    const engine::World &BoardWorld() const { return world; }
    engine::World &FxWorld() { return fx; }
    const engine::World &FxWorld() const { return fx; }
    engine::ObjectId ProjectileId() const { return projectileId; }
    uint32_t HeldButtons() const;
    size_t ChordCancelledPresses() const { return chords.Cancelled(); }

    // A log line for each resolved shot, state change and refusal (the demo
    // prints them). Optional.
    void SetLog(std::function<void(const std::string &)> log) { logger = std::move(log); }

    static const char *SpriteFor(BubbleKind kind, int color, int armor);
    static const char *SpriteFor(ShotType shot);
    static SDL_Color ColorOf(int color);

private:
    struct Commands {
        bool fire = false, pause = false, restart = false, quit = false, precision = false, stats = false;
    };

    void MakeStaticObjects();
    void ResetLevel();   // the level as new: what the constructor and Restart() share
    void BuildLevel();
    void ApplyCommands();
    void OnPrecisionChord();
    void UpdateAim(float dt);
    void UpdatePrecision(float dt);
    void UpdateDescent(float dt);
    void UpdateProjectile(float dt);
    void ResolveShot(const SweepResult &hit);
    void UpdateEffects(float dt);
    void UpdateFeedback(float dt);
    void SyncTransforms();
    void CheckDefeat();
    void Win();
    void Lose(const char *why);
    void DestroyProjectile();
    ShotType Roll();
    void RefreshQueue();
    bool Valid(ShotType shot) const;
    void Say(const char *text, engine::Vec2 where, SDL_Color color, float life = 1.1f);
    void Log(const std::string &line);

    // Effects: optional, from the hard-limited effects pool.
    engine::GameObject *SpawnFx(engine::Vec2 center, float size, const char *sprite, SDL_Color color, int layer);
    // One flying shard; false when the effects pool is full. Its speed is
    // `minSpeed` plus up to `speedSpread`, in a random direction, kicked up by `lift`.
    bool ShardFx(engine::Vec2 center, SDL_Color color, float size, float life, float minSpeed, uint32_t speedSpread,
                 float lift);
    void PopFx(engine::Vec2 center, SDL_Color color);
    void BlastFx(engine::Vec2 center);
    void ShatterFx(engine::Vec2 center);
    void DropFx(engine::Vec2 center, const char *sprite);

    engine::Timeline &clock;
    GameConfig config;

    // Declared before everything that refers to them, so they outlive it.
    engine::World world;
    engine::World fx;
    Board board;
    engine::EventManager events;
    engine::InputEvents input;
    engine::ChordEvents chords;

    Layout layout;
    Phase phase = Phase::Playing;
    Commands commands;
    bool quitRequested = false;
    bool showStats = false;   // a view preference: survives restarts
    bool levelBuilt = false;

    engine::ObjectId launcherId = engine::NO_OBJECT;
    engine::ObjectId ceilingId = engine::NO_OBJECT;
    engine::ObjectId projectileId = engine::NO_OBJECT;

    std::mt19937 rng;     // the shot queue
    std::mt19937 fxRng;   // effects only, so they never change the game
    ShotType current, next;

    int score = 0, combo = 0, bestCombo = 0, shotsFired = 0, shotSerial = 0;
    ShotReport lastShot;

    float descentTimer = DESCENT_PERIOD, descentPeriod = DESCENT_PERIOD;
    int descents = 0;
    float offset = 0.0f;   // how far the board has slid down, animated towards descents * ROW_HEIGHT

    PrecisionState precision = PrecisionState::Ready;
    float precisionRemaining = 0.0f, precisionCooldown = 0.0f;
    int precisionActivations = 0, precisionRejections = 0;
    bool chordLockout = false;
    float aimBeforeChord = 0.0f;   // the aim when the first chord key went down

    int restarts = 0, fireRefused = 0, fxSkipped = 0;
    std::array<Feedback, 10> feedback{};
    size_t feedbackNext = 0;
    std::string status;
    std::function<void(const std::string &)> logger;
    std::vector<engine::EventManager::HandlerId> handlers;
};

} // namespace bubble
