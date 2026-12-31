#include "Game.hpp"

#include "Palette.hpp"

#include "engine/Components.hpp"
#include "engine/Memory.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>

namespace si {

using engine::Event;
using engine::GameObject;
using engine::InputState;
using engine::NO_OBJECT;
using engine::ObjectId;
using engine::Renderable;
using engine::RigidBody;
using engine::Transform;

namespace {

constexpr float PI = 3.14159265358979f;
constexpr float DEG = PI / 180.0f;

// Object kinds. Each maps to one budget category (KIND_TABLE).
constexpr const char *KIND_PLAYER = "player";
constexpr const char *KIND_RING = "player_ring";
constexpr const char *KIND_SPAWN = "player_spawn";
constexpr const char *KIND_INVADER = "invader";
constexpr const char *KIND_BOSS = "boss";
constexpr const char *KIND_BOSS_SHIELD = "boss_shield";
constexpr const char *KIND_BARRIER = "barrier";
constexpr const char *KIND_PLAYER_SHOT = "player_shot";
constexpr const char *KIND_ENEMY_SHOT = "enemy_shot";
constexpr const char *KIND_PICKUP = "pickup";
constexpr const char *KIND_EFFECT = "effect";

struct KindCategory {
    const char *kind;
    Category category;
};
constexpr KindCategory KIND_TABLE[] = {
    {KIND_PLAYER, Category::Player},         {KIND_RING, Category::Player},
    {KIND_SPAWN, Category::Player},
    {KIND_INVADER, Category::Invader},       {KIND_BOSS, Category::Boss},
    {KIND_BOSS_SHIELD, Category::Boss},      {KIND_BARRIER, Category::Barrier},
    {KIND_PLAYER_SHOT, Category::PlayerShot}, {KIND_ENEMY_SHOT, Category::EnemyShot},
    {KIND_PICKUP, Category::Pickup},         {KIND_EFFECT, Category::Effect},
};

Category CategoryOfKind(const std::string &kind) {
    for (const KindCategory &k : KIND_TABLE) {
        if (kind == k.kind) return k.category;
    }
    return Category::Effect;
}

// Draw order for systems::Render: lower layers first.
constexpr int LAYER_BARRIER = 1;
constexpr int LAYER_INVADER = 2;
constexpr int LAYER_BOSS = 2;
constexpr int LAYER_SHIELD = 3;
constexpr int LAYER_PICKUP = 4;
constexpr int LAYER_SHOT = 5;
constexpr int LAYER_PLAYER = 5;
constexpr int LAYER_FX = 6;

constexpr float SHIELD_W = 340.0f;
constexpr float SHIELD_H = 176.0f;
constexpr float RING_W = 116.0f;
constexpr float RING_H = 72.0f;
constexpr float PICKUP_SIZE = 44.0f;

Rect RectOf(const Transform &t) { return {t.position.x, t.position.y, t.size.x, t.size.y}; }

template <class T>
bool Grow(size_t &have, size_t need) {
    if (need <= have) return true;
    if (!engine::ReservePool<T>(need)) return false;   // objects of T alive: the engine refuses, we keep the old pool
    have = need;
    return true;
}

} // namespace

const char *StateName(GameState s) {
    switch (s) {
    case GameState::Title: return "title";
    case GameState::WaveIntro: return "wave intro";
    case GameState::Playing: return "playing";
    case GameState::WaveClear: return "wave clear";
    case GameState::Victory: return "victory";
    case GameState::Defeat: return "defeat";
    }
    return "?";
}

bool ReserveComponentPools(const Capacities &caps) {
    // What is already reserved, per type, for this process (TypePools are
    // process-wide). A second Game reuses them; a larger plan grows them,
    // which the engine allows only while none of that type is alive.
    static struct {
        size_t transform = 0, renderable = 0, rigid = 0, collider = 0, input = 0, path = 0;
        size_t invader = 0, barrier = 0, projectile = 0, pickup = 0, effect = 0, player = 0, boss = 0;
        size_t respawn = 0, spawn = 0;
    } have;
    const size_t total = caps.Total();
    const size_t shots = caps[Category::PlayerShot] + caps[Category::EnemyShot];
    const size_t movers = caps[Category::Player] + shots + caps[Category::Pickup] + caps[Category::Effect];
    bool ok = true;
    ok &= Grow<Transform>(have.transform, total);                     // every object
    ok &= Grow<Renderable>(have.renderable, total);                   // every object
    ok &= Grow<RigidBody>(have.rigid, movers);                        // turret, shots, pickups, sparks
    ok &= Grow<engine::Collider>(have.collider, caps[Category::Pickup]);   // pickups are triggers
    ok &= Grow<InputState>(have.input, caps[Category::Player]);
    ok &= Grow<engine::PathMover>(have.path, caps[Category::Boss]);
    ok &= Grow<engine::Respawn>(have.respawn, caps[Category::Player]);      // the turret
    ok &= Grow<engine::SpawnPoint>(have.spawn, caps[Category::Player]);     // where it comes back
    ok &= Grow<Invader>(have.invader, caps[Category::Invader]);
    ok &= Grow<BarrierCell>(have.barrier, caps[Category::Barrier]);
    ok &= Grow<Projectile>(have.projectile, shots);
    ok &= Grow<Pickup>(have.pickup, caps[Category::Pickup]);
    ok &= Grow<Effect>(have.effect, caps[Category::Effect]);
    ok &= Grow<PlayerShip>(have.player, caps[Category::Player]);
    ok &= Grow<BossPart>(have.boss, caps[Category::Boss]);
    return ok;
}

// =============================================================================
// Construction and the input pipeline
// =============================================================================

Game::Game(engine::Timeline &timeline, Config config)
    : clock(timeline), cfg(std::move(config)), eventManager(&timeline), gameEvents(&timeline), budget(cfg.capacities), rng(cfg.seed),
      fxRng(cfg.seed ^ 0x9e3779b9u) {
    // Memory first, before a single object exists. The World's GameObjects
    // come from one reserved pool with overflow OFF - a hard limit, so
    // TryCreate() returns nullptr instead of quietly using new - and every
    // component type gets a pool sized so it can never overflow.
    const size_t worldCapacity = cfg.worldCapacityOverride ? cfg.worldCapacityOverride : cfg.capacities.Total();
    world.ReserveObjects(worldCapacity, /*overflowToHeap=*/false);
    ReserveComponentPools(cfg.capacities);
    members.reserve(cfg.capacities[Category::Invader]);
    targets.reserve(cfg.capacities[Category::Barrier] + cfg.capacities[Category::Invader] + 4);
    invaderBoxes.reserve(cfg.capacities[Category::Invader]);

    const auto report = [](const Event &event, std::exception_ptr error) {
        try {
            if (error) std::rethrow_exception(error);
        } catch (const std::exception &e) {
            std::fprintf(stderr, "[events] %s: %s\n", event.Describe().c_str(), e.what());
        } catch (...) {
            std::fprintf(stderr, "[events] %s: unknown handler exception\n", event.Describe().c_str());
        }
    };
    for (engine::EventManager *m : {&eventManager, &gameEvents}) {
        m->SetSecondsPerTic(cfg.fallbackSecondsPerTic);
        m->SetErrorHandler(report);
    }
    // Registered once for the Game's whole life; InputEvents and
    // SequenceEvents come and go underneath (ResetInputPipeline).
    inputHandler = eventManager.Register(engine::events::INPUT, [this](const Event &e) { OnInput(e); });
    sequenceHandler = eventManager.Register(engine::events::SEQUENCE, [this](const Event &e) { OnSequence(e); });
    pressHandler = eventManager.Register(engine::events::PRESS, [this](const Event &e) { OnPress(e); });
    chordHandler = eventManager.Register(engine::events::CHORD, [this](const Event &e) { OnChord(e); });
    spawnHandler = gameEvents.Register(engine::events::SPAWN, [this](const Event &e) { OnSpawn(e); });
    respawns = std::make_unique<engine::RespawnEvents>(gameEvents, world, engine::ObjectFilter{}, cfg.downTime);
    ResetInputPipeline();
    boss.Reset(cfg.boss);
    lives = cfg.startLives;
}

Game::~Game() {
    // Handlers and the systems that registered them go before the objects;
    // nothing queued may run once the Game is gone.
    respawns.reset();   // cancels a pending spawn and unregisters its handlers
    chords.reset();
    sequences.reset();
    input.reset();
    eventManager.Unregister(inputHandler);
    eventManager.Unregister(sequenceHandler);
    eventManager.Unregister(pressHandler);
    eventManager.Unregister(chordHandler);
    gameEvents.Unregister(spawnHandler);
    eventManager.Clear();
    gameEvents.Clear();
    world.Clear();
}

void Game::ResetInputPipeline() {
    // Called at start, restart, resume and focus regain - never from inside
    // EventManager::Handle(), which may still call a handler it already
    // picked, so destroying SequenceEvents there would leave it dangling.
    if (handling) return;
    chords.reset();
    sequences.reset();
    input.reset();
    std::vector<engine::KeyBinding> bindings = {
        {cfg.keyLeft, InputState::Left},
        {cfg.keyRight, InputState::Right},
        {cfg.keyFire, InputState::Action},
    };
    input = std::make_unique<engine::InputEvents>(eventManager, std::move(bindings));
    sequences = std::make_unique<engine::SequenceEvents>(eventManager, cfg.doubleTapGap);
    sequences->Add("dash_left", {cfg.keyLeft, cfg.keyLeft});
    sequences->Add("dash_right", {cfg.keyRight, cfg.keyRight});
    // The strafe shot: a direction and fire pressed together. With presses
    // on, fire's own action comes from the engine's "press" event, which for
    // a chord key waits one chord window and is cancelled if the chord
    // completes in that time - so the chord replaces the normal shot instead
    // of following it. Movement still reads "input", so it never waits.
    chords = std::make_unique<engine::ChordEvents>(eventManager, cfg.chordWindow);
    chords->Add("strafe_left", {cfg.keyLeft, cfg.keyFire});
    chords->Add("strafe_right", {cfg.keyRight, cfg.keyFire});
    chords->SetPresses(true);

    // Keys already held - pressed during a pause, before a restart, while the
    // window was in the background - are learned without being acted on. The
    // new InputEvents sees them down now, so it raises nothing more for them
    // until they are released and pressed again, and the "down" events this
    // first Update raises are dropped before any handler (SequenceEvents and
    // ChordEvents included) sees them: such a key is neither a shot, half a
    // double tap, nor half a chord.
    // This manager carries only input, so clearing its queue loses nothing else.
    input->Update(playerId, keys);
    eventManager.Clear();
    fireArmed = false;   // firing needs a fresh press of the fire key
    tapBuffer = 0.0f;
    if (GameObject *p = world.Find(playerId)) {
        // Movement keys still held keep the turret moving: held means held.
        p->Get<InputState>()->buttons = input->Buttons();
    }
}

void Game::OnInput(const Event &e) {
    if (GameObject *p = world.Find(playerId)) {
        if (InputState *in = p->Get<InputState>()) engine::InputEvents::Apply(e, *in);
    }
    if (static_cast<SDL_Scancode>(e.GetInt("key")) == cfg.keyFire) {
        const bool down = e.GetBool("down");
        // Letting go stops auto-repeat at once. Going down does not fire
        // here: the shot waits for the engine's "press" (OnPress), which a
        // strafe chord may cancel.
        if (!down) fireArmed = false;
        if (down && state == GameState::Title) pendingStart = true;   // started after Handle() returns
    }
}

void Game::QueueShot() {
    // One shot for this press, fired within tapBuffer seconds even if the
    // key was already let go; and auto-repeat if it is still held.
    const GameObject *p = world.Find(playerId);
    fireArmed = p && p->Get<InputState>()->Held(InputState::Action);
    tapBuffer = cfg.tapBuffer;
}

void Game::OnPress(const Event &e) {
    if (static_cast<SDL_Scancode>(e.GetInt("key")) == cfg.keyFire) QueueShot();
}

void Game::OnChord(const Event &e) {
    const std::string name = e.GetText("name");
    const int dir = name == "strafe_left" ? -1 : (name == "strafe_right" ? 1 : 0);
    if (dir == 0) return;
    // The chord took fire's press. If the strafe cannot happen, give the
    // press back as an ordinary shot, so pressing fire is never wasted.
    if (RequestStrafe(dir) != StrafeResult::Fired) QueueShot();
}

StrafeResult Game::RequestStrafe(int direction) {
    if (direction == 0 || !PlayerControllable() || state != GameState::Playing) {
        ++stats.strafeRejectedState;
        return StrafeResult::RejectedState;
    }
    if (strafeCooldown > 0.0f) {
        ++stats.strafeRejectedCooldown;   // rejected: the cooldown is left exactly as it was
        return StrafeResult::RejectedCooldown;
    }
    if (!SpawnStrafeVolley(direction)) {
        ++stats.strafeRejectedRoom;       // the pools could not hold it: nothing made, nothing consumed
        return StrafeResult::RejectedRoom;
    }
    strafeCooldown = cfg.strafeCooldown;
    // The weapon was just used: no ordinary shot on top of the volley.
    fireCooldown = std::max(fireCooldown, upgrades.FireInterval(cfg.fireInterval, cfg.rapidInterval, cfg.spreadIntervalFactor));
    ++stats.strafes;
    return StrafeResult::Fired;
}

void Game::OnSequence(const Event &e) {
    const std::string name = e.GetText("name");
    if (name == "dash_left") RequestDash(-1);
    else if (name == "dash_right") RequestDash(1);
}

void Game::OnSpawn(const Event &e) {
    // RespawnEvents' own "spawn" handler stands the turret back on its
    // SpawnPoint (systems::PlaceAtSpawn); this one is the game's part.
    if (e.GetObject("object") != playerId) return;
    wrecked = false;
    if (state == GameState::Defeat) return;   // the last life: no comeback
    protection = std::max(protection, cfg.respawnProtection);
    if (const GameObject *sp = world.Find(spawnPointId)) Burst(sp->Get<Transform>()->Center(), palette::SHIELD, 10, 200.0f, 0.4f);
}

DashResult Game::RequestDash(int direction) {
    if (!PlayerControllable() || direction == 0) {
        ++stats.dashRejectedState;
        return DashResult::RejectedState;
    }
    if (dashRemaining > 0.0f || dashCooldown > 0.0f) {
        ++stats.dashRejectedCooldown;   // rejected: the cooldown is left exactly as it was
        return DashResult::RejectedCooldown;
    }
    const Rect box = PlayerBox();
    const float room = direction < 0 ? box.Left() - FIELD_LEFT : FIELD_RIGHT - box.Right();
    const float travel = std::min(cfg.dashDistance, room);
    if (travel < cfg.dashMinTravel) {
        ++stats.dashRejectedBlocked;    // against the wall: nothing happens, nothing is consumed
        return DashResult::RejectedBlocked;
    }
    dashDir = direction;
    dashRemaining = cfg.dashDuration;
    dashSpeed = travel / cfg.dashDuration;   // ends exactly at the clamped target, inside the field
    dashCooldown = cfg.dashCooldown;
    ++stats.dashes;
    Burst(box.Center(), palette::PLAYER, 6, 180.0f, 0.25f);
    return DashResult::Started;
}

// =============================================================================
// Commands
// =============================================================================

void Game::Start() {
    if (state == GameState::Title) NewGame(0);
}

void Game::Restart() {
    const int restarts = stats.restarts + 1;
    NewGame(0);
    stats.restarts = restarts;
}

bool Game::TogglePause(PauseReason reason) {
    SetPaused(!paused, reason);
    return paused;
}

void Game::SetPaused(bool wantPaused, PauseReason reason) {
    if (wantPaused == paused) return;
    if (wantPaused) {
        if (state == GameState::Title || state == GameState::Victory || state == GameState::Defeat) return;
        paused = true;
        pauseReason = reason;
        // The engine's game timeline: Engine::Run's dt becomes 0, the event
        // timeline stops (no sequence can complete), animations hold.
        clock.Pause();
        if (GameObject *p = world.Find(playerId)) {
            p->Get<InputState>()->buttons = 0;
            p->Get<RigidBody>()->velocity = {0.0f, 0.0f};
        }
    } else {
        paused = false;
        pauseReason = PauseReason::None;
        clock.Unpause();
        ResetInputPipeline();   // nothing pressed during the pause shoots or dashes now
    }
}

void Game::DebugStartWave(int index) { NewGame(std::clamp(index, 0, WAVE_COUNT - 1)); }

// =============================================================================
// Lifecycle
// =============================================================================

void Game::NewGame(int firstWave) {
    if (paused) {
        paused = false;
        pauseReason = PauseReason::None;
        clock.Unpause();
    }
    DestroyEverything();

    score = 0;
    lives = cfg.startLives;
    stats = GameStats{};
    upgrades.Reset();
    drops.Reset();
    rng.seed(cfg.seed);
    fxRng.seed(cfg.seed ^ 0x9e3779b9u);
    boss.Reset(cfg.boss);
    bossId = bossShieldId = NO_OBJECT;
    bossClock = 0.0;
    bossFlash = bossBurstTimer = 0.0f;
    motion = FormationMotion{};
    formationTotal = formationAlive = 0;
    formationSpeed = 0.0f;
    enemyFireTimer = 0.0f;
    chargingId = NO_OBJECT;
    fireCooldown = dashCooldown = dashRemaining = dashSpeed = protection = 0.0f;
    strafeCooldown = tapBuffer = 0.0f;
    wrecked = false;
    dashDir = 0;
    defeatReason = DefeatReason::None;
    pendingStart = false;
    simSeconds = 0.0;
    playerId = ringId = spawnPointId = NO_OBJECT;
    triggers.Clear();
    // A fresh RespawnEvents: no pending spawn or death survives a restart.
    respawns.reset();
    gameEvents.Clear();
    respawns = std::make_unique<engine::RespawnEvents>(gameEvents, world, engine::ObjectFilter{}, cfg.downTime);

    SpawnPlayer();
    ResetInputPipeline();
    BuildWave(firstWave);
}

void Game::DestroyEverything() {
    world.DestroyIf([](const GameObject &) { return true; });
    world.Flush();
    budget.Reset();
}

void Game::ClearCombatObjects(bool includeEffects) {
    world.Each<Projectile>([this](GameObject &o, Projectile &) { Kill(o); });
    world.Each<Pickup>([this](GameObject &o, Pickup &) { Kill(o); });
    if (includeEffects) world.Each<Effect>([this](GameObject &o, Effect &) { Kill(o); });
    chargingId = NO_OBJECT;
}

void Game::BuildWave(int index) {
    wave = std::clamp(index, 0, WAVE_COUNT - 1);
    const WaveSpec &spec = Wave(wave);

    // The old wave's objects go first, and their slots are flushed back to
    // the pools before a single replacement is made.
    ClearCombatObjects(true);
    world.Each<Invader>([this](GameObject &o, Invader &) { Kill(o); });
    world.Each<BarrierCell>([this](GameObject &o, BarrierCell &) { Kill(o); });
    world.Each<BossPart>([this](GameObject &o, BossPart &) { Kill(o); });
    FlushWorld();
    triggers.Clear();

    motion = FormationMotion{};
    formationTotal = formationAlive = 0;
    formationSpeed = spec.baseSpeed;
    enemyFireTimer = 1.0f + spec.fireInterval;
    chargingId = NO_OBJECT;
    bossId = bossShieldId = NO_OBJECT;
    dashRemaining = 0.0f;
    dashCooldown = 0.0f;
    strafeCooldown = 0.0f;
    fireCooldown = 0.0f;
    drops.NewWave();

    if (spec.boss) BuildBoss();
    else BuildFormation(spec);
    BuildBarriers();

    banner = spec.name;
    bannerSub = spec.subtitle;
    state = GameState::WaveIntro;
    stateTime = 0.0f;
}

void Game::BuildFormation(const WaveSpec &spec) {
    const float width = static_cast<float>(spec.cols - 1) * INVADER_SPACING_X + INVADER_W;
    const float left = (FIELD_LEFT + FIELD_RIGHT) * 0.5f - width * 0.5f;
    for (int r = 0; r < spec.rows; ++r) {
        const EnemyType type = spec.rowTypes[static_cast<size_t>(r)];
        const EnemyStats st = StatsOf(type);
        for (int c = 0; c < spec.cols; ++c) {
            GameObject *o = Spawn(Category::Invader, KIND_INVADER);
            if (!o) continue;   // cannot happen with the planned capacities; never crash on it
            o->Add<Transform>(left + static_cast<float>(c) * INVADER_SPACING_X,
                              spec.top + static_cast<float>(r) * INVADER_SPACING_Y, INVADER_W, INVADER_H);
            Renderable &rd = o->Add<Renderable>(palette::TypeColor(type), LAYER_INVADER);
            rd.sprite = palette::TypeSprite(type);
            rd.frames = 2;
            rd.frameWidth = 12;
            rd.frameHeight = 8;
            rd.frameMs = 550;
            Invader &inv = o->Add<Invader>();
            inv.type = type;
            inv.hp = inv.maxHp = st.hp;
            inv.points = st.points;
            inv.row = r;
            inv.column = c;
            ++formationTotal;
        }
    }
    formationAlive = formationTotal;
}

void Game::BuildBarriers() {
    for (int b = 0; b < BARRIER_COUNT; ++b) {
        const float centerX = FIELD_LEFT + (FIELD_RIGHT - FIELD_LEFT) * (static_cast<float>(b) + 0.5f) / BARRIER_COUNT;
        const float left = centerX - BARRIER_COLS * BARRIER_CELL * 0.5f;
        for (int r = 0; r < BARRIER_ROWS; ++r) {
            for (int c = 0; c < BARRIER_COLS; ++c) {
                if (BARRIER_SHAPE[r][c] != '#') continue;
                GameObject *o = Spawn(Category::Barrier, KIND_BARRIER);
                if (!o) continue;
                o->Add<Transform>(left + static_cast<float>(c) * BARRIER_CELL, BARRIER_TOP + static_cast<float>(r) * BARRIER_CELL,
                                  BARRIER_CELL, BARRIER_CELL);
                o->Add<Renderable>(palette::BARRIER, LAYER_BARRIER);
                BarrierCell &cell = o->Add<BarrierCell>();
                cell.barrier = b;
            }
        }
    }
}

void Game::BuildBoss() {
    // The boss patrols on the engine's PathMover: a pure function of the
    // boss clock (systems::MovePaths), eased at each end. Its shield rides the
    // same path, offset, so the two never drift apart.
    auto path = [](GameObject &o, float dx, float dy) {
        engine::PathMover &pm = o.Add<engine::PathMover>();
        pm.pattern = engine::PathMover::Pattern::Linear;
        pm.origin = {FIELD_LEFT + 40.0f + dx, -BOSS_H + dy};
        pm.offset = {(FIELD_RIGHT - FIELD_LEFT) - BOSS_W - 80.0f, 0.0f};
        pm.period = 11.0f;
        pm.phase = 0.25f;   // start in the middle, heading right
    };
    if (GameObject *b = Spawn(Category::Boss, KIND_BOSS)) {
        b->Add<Transform>(0.0f, -BOSS_H, BOSS_W, BOSS_H);
        Renderable &r = b->Add<Renderable>(palette::BOSS, LAYER_BOSS);
        r.sprite = sprite::BOSS;
        r.frames = 2;
        r.frameWidth = 36;
        r.frameHeight = 16;
        r.frameMs = 260;
        b->Add<BossPart>();
        path(*b, 0.0f, 0.0f);
        bossId = b->Id();
    }
    if (GameObject *s = Spawn(Category::Boss, KIND_BOSS_SHIELD)) {
        s->Add<Transform>(0.0f, -BOSS_H, SHIELD_W, SHIELD_H);
        Renderable &r = s->Add<Renderable>(palette::WithAlpha(palette::SHIELD, 170), LAYER_SHIELD);
        r.sprite = sprite::BOSS_SHIELD;
        s->Add<BossPart>().shield = true;
        path(*s, -(SHIELD_W - BOSS_W) * 0.5f, -(SHIELD_H - BOSS_H) * 0.5f);
        bossShieldId = s->Id();
    }
    boss.Reset(cfg.boss);
    bossClock = 0.0;
    bossFlash = bossBurstTimer = 0.0f;
    engine::systems::MovePaths(world, bossClock);
}

void Game::SpawnPlayer() {
    // A hidden SpawnPoint (no Renderable): where systems::PlaceAtSpawn stands
    // the turret, bottom-centre to bottom-centre, when it respawns.
    if (GameObject *sp = Spawn(Category::Player, KIND_SPAWN)) {
        sp->Add<Transform>((FIELD_LEFT + FIELD_RIGHT) * 0.5f - PLAYER_W * 0.5f, PLAYER_Y, PLAYER_W, PLAYER_H);
        sp->Add<engine::SpawnPoint>(0);
        spawnPointId = sp->Id();
    }
    if (GameObject *p = Spawn(Category::Player, KIND_PLAYER)) {
        p->Add<Transform>((FIELD_LEFT + FIELD_RIGHT) * 0.5f - PLAYER_W * 0.5f, PLAYER_Y, PLAYER_W, PLAYER_H);
        p->Add<RigidBody>();   // gravity off: StepPhysics only integrates its velocity
        Renderable &r = p->Add<Renderable>(palette::PLAYER, LAYER_PLAYER);
        r.sprite = sprite::PLAYER;
        p->Add<InputState>();
        p->Add<PlayerShip>();
        p->Add<engine::Respawn>();   // spawn point 0; RespawnEvents counts its deaths
        playerId = p->Id();
        playerPrev = RectOf(*p->Get<Transform>());
    }
    if (GameObject *ring = Spawn(Category::Player, KIND_RING)) {
        ring->Add<Transform>(0.0f, 0.0f, RING_W, RING_H);
        Renderable &r = ring->Add<Renderable>(palette::WithAlpha(palette::SHIELD, 0), LAYER_FX);
        r.sprite = sprite::RING;
        r.visible = false;
        ringId = ring->Id();
    }
}

void Game::EnterPlaying() {
    state = GameState::Playing;
    stateTime = 0.0f;
    if (BossWave()) boss.Begin();
}

void Game::EnterWaveClear() {
    state = GameState::WaveClear;
    stateTime = 0.0f;
    ++stats.wavesCleared;
    ClearCombatObjects(false);   // stray shots and pickups do not carry into the next wave
    char line[64];
    std::snprintf(line, sizeof line, "WAVE %d CLEARED", wave + 1);
    banner = line;
    bannerSub = wave + 1 < WAVE_COUNT ? Wave(wave + 1).name : "";
}

void Game::EnterVictory() {
    state = GameState::Victory;
    stateTime = 0.0f;
    ++stats.wavesCleared;
    ClearCombatObjects(false);
    banner = "VICTORY";
    bannerSub = "The Warden is down. The line held.";
}

void Game::EnterDefeat(DefeatReason reason) {
    state = GameState::Defeat;
    stateTime = 0.0f;
    defeatReason = reason;
    dashRemaining = 0.0f;
    ClearCombatObjects(false);
    banner = "DEFEAT";
    bannerSub = reason == DefeatReason::Landed ? "The invaders reached the defense line." : "All your lives were lost.";
}

// =============================================================================
// The frame
// =============================================================================

void Game::Update(float dt) {
    if (paused) return;   // nothing moves, fires, ticks or expires; P and R still arrive as commands
    if (!(dt > 0.0f)) dt = 0.0f;
    dt = std::min(dt, cfg.maxStep);
    simSeconds += dt;
    stateTime += dt;

    // Input: the engine turns key changes into "input" events, SequenceEvents
    // turns two quick presses of one key into a "sequence" event. Two Handle()
    // calls: the first runs the input events (and raises any sequence), the
    // second runs that sequence, so a dash starts on the frame of the second tap.
    input->Update(playerId, keys);
    handling = true;
    eventManager.Handle();
    eventManager.Handle();
    handling = false;
    respawns->Update();     // retries a spawn the queue once refused (there are no death zones)
    gameEvents.Handle();    // the turret's death and, a second of gameplay time later, its spawn
    if (pendingStart) {
        pendingStart = false;
        Start();
    }

    switch (state) {
    case GameState::Title:
        break;
    case GameState::WaveIntro:
        StepWorld(dt, false);
        if (stateTime >= cfg.introTime) EnterPlaying();
        break;
    case GameState::Playing:
        StepWorld(dt, true);
        break;
    case GameState::WaveClear:
        StepWorld(dt, false);
        if (stateTime >= cfg.clearTime && wave + 1 < WAVE_COUNT) BuildWave(wave + 1);
        break;
    case GameState::Victory:
    case GameState::Defeat:
        StepWorld(dt, false);
        break;
    }
    FlushWorld();
}

void Game::StepWorld(float dt, bool combat) {
    TickTimers(dt, combat);
    RecordPrevious();
    DrivePlayer(dt);
    if (combat) {
        if (BossWave()) StepBoss(dt);
        else MarchFormation(dt);
    }
    // The engine moves everything with a RigidBody: shots, pickups, sparks and
    // the turret. Nothing in this world has a Solid collider and no body has
    // gravity, so this is plain velocity integration - no platformer gravity,
    // no push-out. Hits are found afterwards along each shot's whole path.
    engine::systems::StepPhysics(world, dt);
    ClampPlayer();
    TryFire(dt, combat);
    ResolveProjectiles();
    if (combat && !BossWave()) FormationVsBarriers();
    CollectPickups();
    StepEffects(dt);
    UpdatePlayerVisual();
    Cleanup();
    if (combat && !BossWave()) CheckFormationEnd();
}

void Game::TickTimers(float dt, bool combat) {
    dashCooldown = std::max(0.0f, dashCooldown - dt);
    strafeCooldown = std::max(0.0f, strafeCooldown - dt);
    if (combat) {
        // Gameplay time only: banners, pauses and end screens do not run these down.
        protection = std::max(0.0f, protection - dt);
        upgrades.Tick(dt);
        drops.Tick(dt);
    }
    bossFlash = std::max(0.0f, bossFlash - dt);
}

void Game::RecordPrevious() {
    if (const GameObject *p = world.Find(playerId)) playerPrev = RectOf(*p->Get<Transform>());
    world.Each<Transform, Projectile>([](GameObject &, Transform &t, Projectile &shot) { shot.prevCenter = t.Center(); });
}

void Game::DrivePlayer(float dt) {
    GameObject *p = world.Find(playerId);
    if (!p) return;
    RigidBody &body = *p->Get<RigidBody>();
    body.velocity = {0.0f, 0.0f};
    if (!PlayerControllable()) {
        dashRemaining = 0.0f;
        return;
    }
    if (dt <= 0.0f) return;

    if (dashRemaining > 0.0f) {
        // The dash's own motion replaces normal movement. Only the part of
        // the frame the dash still covers is applied, so its length is the
        // same at any frame rate.
        const float step = std::min(dt, dashRemaining);
        dashRemaining -= step;
        body.velocity.x = static_cast<float>(dashDir) * dashSpeed * (step / dt);
        const Transform &t = *p->Get<Transform>();
        SpawnEffect(t.Center(), t.size, {0.0f, 0.0f}, palette::WithAlpha(palette::PLAYER, 110), 0.18f, -60.0f, LAYER_FX);
        return;
    }
    const InputState &in = *p->Get<InputState>();
    float dir = 0.0f;
    if (in.Held(InputState::Left)) dir -= 1.0f;
    if (in.Held(InputState::Right)) dir += 1.0f;
    body.velocity.x = dir * cfg.playerSpeed;
}

void Game::ClampPlayer() {
    GameObject *p = world.Find(playerId);
    if (!p) return;
    Transform &t = *p->Get<Transform>();
    const float maxX = FIELD_RIGHT - t.size.x;
    if (t.position.x < FIELD_LEFT) {
        t.position.x = FIELD_LEFT;
        dashRemaining = 0.0f;
    } else if (t.position.x > maxX) {
        t.position.x = maxX;
        dashRemaining = 0.0f;
    }
    t.position.y = PLAYER_Y;
    if (GameObject *ring = world.Find(ringId)) {
        Transform &rt = *ring->Get<Transform>();
        rt.position = {t.Center().x - rt.size.x * 0.5f, t.Center().y - rt.size.y * 0.5f};
    }
}

void Game::UpdatePlayerVisual() {
    GameObject *p = world.Find(playerId);
    if (!p) return;
    Renderable &r = *p->Get<Renderable>();
    // Protection blinks the turret and tints it pale; a dash flashes it white.
    const bool blinkOff = protection > 0.0f && std::fmod(simSeconds, 0.16) > 0.09;
    r.visible = !wrecked && !blinkOff && state != GameState::Defeat;
    r.color = Dashing() ? palette::WHITE : (protection > 0.0f ? palette::Mix(palette::PLAYER, palette::WHITE, 0.55f) : palette::PLAYER);
    if (GameObject *ring = world.Find(ringId)) {
        Renderable &rr = *ring->Get<Renderable>();
        rr.visible = upgrades.shield > 0 && r.visible;
        rr.color = palette::WithAlpha(palette::SHIELD, upgrades.shield >= 2 ? 210 : 120);
    }
}

// --- the formation -----------------------------------------------------------

void Game::GatherMembers() {
    members.clear();
    world.Each<Transform, Invader>([this](GameObject &o, Transform &t, Invader &inv) {
        if (inv.dead) return;
        members.push_back(FormationMember{o.Id(), inv.column, inv.row, t.Left(), t.Top(), t.Right(), t.Bottom()});
    });
}

FormationBounds Game::CurrentBounds() const {
    FormationBounds b;
    world.Each<Transform, Invader>([&b](const GameObject &, const Transform &t, const Invader &inv) {
        if (!inv.dead) Include(b, t.Left(), t.Top(), t.Right(), t.Bottom());
    });
    return b;
}

void Game::MarchFormation(float dt) {
    GatherMembers();
    const FormationBounds bounds = ComputeBounds(members);
    formationAlive = bounds.alive;
    if (bounds.alive == 0) return;

    const WaveSpec &spec = Wave(wave);
    formationSpeed = FormationSpeed(spec.baseSpeed, spec.maxSpeed, bounds.alive, formationTotal);
    FormationStep step;
    if (cfg.formationMoves) {
        step = si::StepFormation(motion, bounds, formationSpeed, dt, FIELD_LEFT, FIELD_RIGHT, spec.descend);
    }
    // The march animation quickens with the formation.
    const int frameMs = std::clamp(static_cast<int>(550.0f * spec.baseSpeed / std::max(1.0f, formationSpeed)), 130, 550);
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(simSeconds) * 38.0f);

    world.Each<Transform, Invader, Renderable>([&](GameObject &, Transform &t, Invader &inv, Renderable &r) {
        if (inv.dead) return;
        t.position.x += step.dx;
        t.position.y += step.dy;
        inv.flash = std::max(0.0f, inv.flash - dt);
        r.frameMs = frameMs;
        SDL_Color c = palette::TypeColor(inv.type);
        if (inv.maxHp > 1 && inv.hp < inv.maxHp) {
            // Armour cracks toward red as it is worn down.
            c = palette::Mix(c, {255, 90, 120, 255}, 0.45f * static_cast<float>(inv.maxHp - inv.hp));
        }
        if (inv.charge >= 0.0f) c = palette::Mix(c, {255, 255, 190, 255}, 0.35f + 0.65f * pulse);   // about to fire
        if (inv.flash > 0.0f) c = palette::WHITE;
        r.color = c;
    });
    FormationFire(dt);
}

void Game::FormationFire(float dt) {
    if (!cfg.enemyFire) return;
    const WaveSpec &spec = Wave(wave);
    GatherMembers();   // positions after this frame's march

    // A chosen shooter glows for chargeTime, then fires - if it still lives.
    if (chargingId != NO_OBJECT) {
        GameObject *o = world.Find(chargingId);
        Invader *inv = o ? o->Get<Invader>() : nullptr;
        if (!inv || inv->dead) {
            chargingId = NO_OBJECT;
        } else {
            inv->charge -= dt;
            if (inv->charge > 0.0f) return;
            inv->charge = -1.0f;
            chargingId = NO_OBJECT;
            const EnemyStats st = StatsOf(inv->type);
            const Transform &t = *o->Get<Transform>();
            const Vec2 origin = {t.Center().x, t.Bottom() + cfg.enemyShotH * 0.5f + 1.0f};
            const float speed = spec.shotSpeed * st.shotSpeedFactor;
            Vec2 velocity = {0.0f, speed};
            // An aimed shot leans toward the turret, but only from the
            // formation's lowest row: nothing friendly is below it, so the
            // angled shot cannot cross a friendly ship.
            if (st.aims && t.Bottom() >= ComputeBounds(members).bottom - 1.0f) {
                const float angle = std::clamp(std::atan2(PlayerBox().Center().x - origin.x, PLAYER_Y - origin.y), -0.32f, 0.32f);
                velocity = {std::sin(angle) * speed, std::cos(angle) * speed};
            }
            SpawnShot(Team::Enemy, origin, velocity, {cfg.enemyShotW, cfg.enemyShotH}, 1, true, false);
            return;
        }
    }

    enemyFireTimer -= dt;
    if (enemyFireTimer > 0.0f) return;
    enemyFireTimer = spec.fireInterval * (0.8f + 0.4f * Random01());
    if (wrecked) return;   // no shots at an empty turret

    int inFlight = 0;
    world.Each<Projectile>([&inFlight](GameObject &, Projectile &shot) {
        if (shot.formation && !shot.spent) ++inFlight;
    });
    if (inFlight >= spec.maxShots) return;

    const std::vector<size_t> exposed = ExposedShooters(members);
    if (exposed.empty()) return;
    const float playerX = PlayerBox().Center().x;
    int weights[64];
    int total = 0;
    const size_t n = std::min<size_t>(exposed.size(), 64);
    for (size_t i = 0; i < n; ++i) {
        const FormationMember &m = members[exposed[i]];
        const GameObject *o = world.Find(m.id);
        const Invader *inv = o ? o->Get<Invader>() : nullptr;
        int w = inv ? StatsOf(inv->type).pickWeight : 1;
        if (std::fabs((m.left + m.right) * 0.5f - playerX) < 160.0f) w += 2;   // pressure where the turret is
        weights[i] = w;
        total += w;
    }
    int roll = static_cast<int>(Random01() * static_cast<float>(total));
    size_t chosen = 0;
    for (size_t i = 0; i < n; ++i) {
        if (roll < weights[i]) {
            chosen = i;
            break;
        }
        roll -= weights[i];
    }
    if (GameObject *o = world.Find(members[exposed[chosen]].id)) {
        o->Get<Invader>()->charge = cfg.chargeTime;
        chargingId = o->Id();
    }
}

void Game::FormationVsBarriers() {
    // Invaders that sink into a barrier eat through it (engine overlap test).
    invaderBoxes.clear();
    float lowest = 0.0f;
    world.Each<Transform, Invader>([this, &lowest](GameObject &, Transform &t, Invader &inv) {
        if (inv.dead) return;
        invaderBoxes.push_back(&t);
        lowest = std::max(lowest, t.Bottom());
    });
    if (invaderBoxes.empty() || lowest <= BARRIER_TOP) return;
    world.Each<Transform, BarrierCell>([this](GameObject &o, Transform &cell, BarrierCell &) {
        for (const Transform *box : invaderBoxes) {
            if (!box->Overlaps(cell)) continue;
            Kill(o);
            ++stats.barrierCellsDestroyed;
            return;
        }
    });
}

void Game::CheckFormationEnd() {
    if (state != GameState::Playing) return;
    const FormationBounds bounds = CurrentBounds();
    if (bounds.alive == 0) {
        EnterWaveClear();
        return;
    }
    if (bounds.bottom >= DEFENSE_LINE_Y) EnterDefeat(DefeatReason::Landed);
}

// --- the boss ----------------------------------------------------------------

void Game::StepBoss(float dt) {
    GameObject *b = world.Find(bossId);
    if (!b) return;
    Transform &t = *b->Get<Transform>();
    GameObject *shield = world.Find(bossShieldId);

    if (!boss.Defeated()) {
        bossClock += dt;
        if (boss.Phase() == BossPhase::Entering) {
            // Slide in from above: ease the path's origin down to its height.
            const float k = std::min(1.0f, boss.PhaseTime() / std::max(0.01f, cfg.boss.enterTime));
            const float y = -BOSS_H + (BOSS_Y + BOSS_H) * (1.0f - (1.0f - k) * (1.0f - k));
            b->Get<engine::PathMover>()->origin.y = y;
            if (shield) shield->Get<engine::PathMover>()->origin.y = y - (SHIELD_H - BOSS_H) * 0.5f;
        }
        engine::systems::MovePaths(world, bossClock);
    }

    BossContext ctx;
    ctx.cannon = {t.Center().x, t.Bottom() - 10.0f};
    ctx.playerCenterX = PlayerBox().Center().x;
    ctx.playerY = PLAYER_Y;
    ctx.playerSpeed = cfg.playerSpeed;
    ctx.playerWidth = PLAYER_W;
    for (const BossShot &s : boss.Update(dt, ctx, rng)) {
        const Vec2 size = s.orb ? Vec2{cfg.orbSize, cfg.orbSize} : Vec2{cfg.enemyShotW, cfg.enemyShotH};
        SpawnShot(Team::Enemy, s.origin, s.velocity, size, 1, false, s.orb);
    }
    const BossSignals &sig = boss.Signals();
    if (sig.shieldDropped) {
        Burst(t.Center(), palette::SHIELD, 16, 320.0f, 0.5f);
        // The boss may drop a pickup as its shield falls: the same drop gate
        // (one at a time, three per wave, seven seconds apart) bounds it.
        if (drops.Allows(budget.Live(Category::Pickup), cfg.drops)) {
            SpawnPickup(ChoosePickup(Random01(), upgrades, cfg.upgrades), {t.Center().x, t.Bottom() + 30.0f});
        }
    }
    if (sig.shieldRaised) Burst(t.Center(), palette::SHIELD, 10, 200.0f, 0.4f);

    // Feedback: exposed core pulses red, enraged hull turns warm, hits flash white.
    Renderable &r = *b->Get<Renderable>();
    SDL_Color c = boss.Enraged() ? palette::BOSS_ENRAGED : palette::BOSS;
    if (boss.Vulnerable()) c = palette::Mix(c, palette::BOSS_EXPOSED, 0.35f + 0.35f * std::sin(static_cast<float>(simSeconds) * 9.0f));
    if (bossFlash > 0.0f) c = palette::WHITE;
    if (boss.Defeated()) c = palette::Mix(palette::BOSS_EXPOSED, {60, 40, 40, 255}, std::min(1.0f, boss.PhaseTime()));
    r.color = c;
    if (shield) {
        Renderable &sr = *shield->Get<Renderable>();
        sr.visible = boss.Shielded();
        const bool warning = boss.Stage() == AttackStage::Telegraph;
        const float glow = warning ? 0.5f + 0.5f * std::sin(static_cast<float>(simSeconds) * 20.0f) : 0.0f;
        sr.color = palette::WithAlpha(palette::Mix(palette::SHIELD, palette::WHITE, glow * 0.6f), static_cast<Uint8>(150 + 80 * glow));
    }

    if (boss.Defeated()) {
        bossBurstTimer -= dt;
        if (bossBurstTimer <= 0.0f) {
            bossBurstTimer += 0.16f;
            const Vec2 at = {t.Left() + FxRandom() * t.size.x, t.Top() + FxRandom() * t.size.y};
            Burst(at, FxRandom() < 0.5f ? palette::BOSS_ORB : palette::WHITE, 8, 260.0f, 0.5f);
        }
        if (boss.PhaseTime() >= cfg.bossDeathTime) {
            Burst(t.Center(), palette::WHITE, 30, 420.0f, 0.9f);
            Kill(*b);
            if (shield) Kill(*shield);
            EnterVictory();
        }
    }
}

// --- the turret's weapon -----------------------------------------------------

void Game::TryFire(float dt, bool combat) {
    fireCooldown -= dt;
    if (tapBuffer > 0.0f) tapBuffer = std::max(0.0f, tapBuffer - dt);
    const GameObject *p = world.Find(playerId);
    if (!combat || !p || !PlayerControllable()) {
        tapBuffer = 0.0f;   // a press during a banner, or while down, never fires later
        fireCooldown = std::max(fireCooldown, 0.0f);
        return;
    }
    // A waiting press fires once; a held key that was pressed keeps firing.
    const bool held = fireArmed && p->Get<InputState>()->Held(InputState::Action);
    if (!held && tapBuffer <= 0.0f) {
        fireCooldown = std::max(fireCooldown, 0.0f);
        return;
    }
    if (fireCooldown > 0.0f) return;
    if (!SpawnPlayerVolley()) {
        // The pools could not take the whole volley. Nothing was spent: the
        // cooldown stays ready, so the turret fires the moment a slot frees.
        ++stats.shotsRefused;
        fireCooldown = 0.0f;
        return;
    }
    tapBuffer = 0.0f;
    // Keep the remainder so the held fire rate is the same at any frame rate.
    fireCooldown += upgrades.FireInterval(cfg.fireInterval, cfg.rapidInterval, cfg.spreadIntervalFactor);
    fireCooldown = std::max(fireCooldown, 0.0f);
}

bool Game::SpawnPlayerVolley() {
    const Rect box = PlayerBox();
    const Vec2 muzzle = {box.Center().x, box.Top() - cfg.shotH * 0.5f};
    const bool spread = upgrades.SpreadActive();
    const int n = spread ? 3 : 1;
    if (!budget.Room(Category::PlayerShot, static_cast<size_t>(n))) {
        budget.NoteRefused(Category::PlayerShot);
        return false;
    }
    ObjectId made[3] = {NO_OBJECT, NO_OBJECT, NO_OBJECT};
    for (int i = 0; i < n; ++i) {
        const float angle = spread ? static_cast<float>(i - 1) * cfg.spreadAngleDeg * DEG : 0.0f;
        const Vec2 velocity = {std::sin(angle) * cfg.shotSpeed, -std::cos(angle) * cfg.shotSpeed};
        made[i] = SpawnShot(Team::Player, muzzle, velocity, {cfg.shotW, cfg.shotH}, 1, false, false);
        if (made[i] == NO_OBJECT) {
            // All or nothing: take back what this volley already made.
            for (int j = 0; j < i; ++j) {
                if (GameObject *o = world.Find(made[j])) Kill(*o);
            }
            return false;
        }
    }
    stats.shotsFired += n;
    SpawnEffect(muzzle, {14.0f, 14.0f}, {0.0f, 0.0f}, palette::WithAlpha(palette::PLAYER_SHOT, 200), 0.08f, 120.0f);
    return true;
}

bool Game::SpawnStrafeVolley(int direction) {
    // Three shots fanned toward the way the turret is moving, all or nothing.
    const Rect box = PlayerBox();
    const float dir = direction < 0 ? -1.0f : 1.0f;
    const Vec2 muzzle = {box.Center().x + dir * 14.0f, box.Top() - cfg.shotH * 0.5f};
    if (!budget.Room(Category::PlayerShot, 3)) {
        budget.NoteRefused(Category::PlayerShot);
        return false;
    }
    ObjectId made[3] = {NO_OBJECT, NO_OBJECT, NO_OBJECT};
    for (int i = 0; i < 3; ++i) {
        const float angle = dir * cfg.strafeAnglesDeg[i] * DEG;
        const Vec2 velocity = {std::sin(angle) * cfg.shotSpeed, -std::cos(angle) * cfg.shotSpeed};
        made[i] = SpawnShot(Team::Player, muzzle, velocity, {cfg.shotW + 2.0f, cfg.shotH}, 1, false, false);
        if (made[i] == NO_OBJECT) {
            for (int j = 0; j < i; ++j) {
                if (GameObject *o = world.Find(made[j])) Kill(*o);
            }
            return false;
        }
        world.Find(made[i])->Get<Renderable>()->color = palette::STRAFE_SHOT;
    }
    stats.shotsFired += 3;
    stats.strafeShots += 3;
    SpawnEffect(muzzle, {22.0f, 22.0f}, {0.0f, 0.0f}, palette::WithAlpha(palette::STRAFE_SHOT, 220), 0.12f, 200.0f);
    for (int i = 0; i < 6; ++i) {
        const float a = dir * (20.0f + 6.0f * static_cast<float>(i)) * DEG;
        SpawnEffect(muzzle, {5.0f, 5.0f}, {std::sin(a) * 420.0f, -std::cos(a) * 420.0f}, palette::STRAFE_SHOT, 0.18f, -12.0f);
    }
    return true;
}

// --- shots and what they hit -------------------------------------------------

void Game::BuildTargets() {
    targets.clear();
    world.Each<Transform, BarrierCell>([this](GameObject &o, Transform &t, BarrierCell &) {
        targets.push_back(Target{o.Id(), TargetKind::Barrier, RectOf(t)});
    });
    world.Each<Transform, Invader>([this](GameObject &o, Transform &t, Invader &inv) {
        if (!inv.dead) targets.push_back(Target{o.Id(), TargetKind::Invader, RectOf(t)});
    });
    if (const GameObject *b = world.Find(bossId)) {
        if (!boss.Defeated() && boss.Phase() != BossPhase::Absent) {
            // Shielded, shots stop at the shield bubble; exposed, at the hull.
            const GameObject *s = boss.Shielded() ? world.Find(bossShieldId) : nullptr;
            targets.push_back(Target{bossId, TargetKind::Boss, RectOf(*(s ? s : b)->Get<Transform>())});
        }
    }
    if (PlayerHittable()) {
        // The turret's box over the whole frame: a dash cannot skip a shot.
        targets.push_back(Target{playerId, TargetKind::Player, Union(playerPrev, PlayerBox())});
    }
}

void Game::ResolveProjectiles() {
    BuildTargets();
    const std::function<bool(const Target &)> alive = [this](const Target &target) {
        const GameObject *o = world.Find(target.id);   // nullptr once destroyed - even before the Flush
        if (!o) return false;
        switch (target.kind) {
        case TargetKind::Barrier: return o->Get<BarrierCell>()->hp > 0;
        case TargetKind::Invader: return !o->Get<Invader>()->dead;
        case TargetKind::Boss: return !boss.Defeated() && boss.Phase() != BossPhase::Absent;
        case TargetKind::Player: return PlayerHittable();
        }
        return false;
    };
    world.Each<Transform, Projectile>([&](GameObject &o, Transform &t, Projectile &shot) {
        if (shot.spent) return;
        const Vec2 now = t.Center();
        const Vec2 half = {t.size.x * 0.5f, t.size.y * 0.5f};
        const std::optional<Hit> hit = EarliestHit(shot.prevCenter, now, half, shot.team, targets, alive);
        if (!hit) return;
        const Target target = targets[hit->index];
        const Vec2 impact = {shot.prevCenter.x + (now.x - shot.prevCenter.x) * hit->t,
                             shot.prevCenter.y + (now.y - shot.prevCenter.y) * hit->t};
        shot.spent = true;   // a shot stops at its first impact and never hits again
        t.position = {impact.x - half.x, impact.y - half.y};
        Kill(o);
        ApplyHit(target, shot, impact);
    });
}

void Game::ApplyHit(const Target &target, const Projectile &shot, Vec2 impact) {
    GameObject *o = world.Find(target.id);
    if (!o) return;
    switch (target.kind) {
    case TargetKind::Barrier:
        DamageBarrier(*o, shot.damage, impact);
        break;
    case TargetKind::Invader:
        DamageInvader(*o, shot.damage, impact);
        break;
    case TargetKind::Boss: {
        const BossHit result = boss.TakeHit(shot.damage);
        if (result == BossHit::Deflected) {
            ++stats.bossDeflects;
            Burst(impact, palette::SHIELD, 4, 170.0f, 0.22f);
        } else if (result == BossHit::Damaged || result == BossHit::Killed) {
            ++stats.bossHits;
            bossFlash = 0.07f;
            Burst(impact, palette::BOSS_EXPOSED, 5, 220.0f, 0.3f);
        }
        if (result == BossHit::Killed) {
            score += cfg.bossPoints;   // TakeHit reports Killed exactly once
            ++stats.enemiesKilled;
            bossBurstTimer = 0.0f;
            Burst(o->Get<Transform>()->Center(), palette::WHITE, 20, 380.0f, 0.7f);
        }
        break;
    }
    case TargetKind::Player:
        HitPlayer(impact);
        break;
    }
}

void Game::DamageBarrier(GameObject &object, int damage, Vec2 impact) {
    BarrierCell &cell = *object.Get<BarrierCell>();
    if (cell.hp <= 0) return;
    cell.hp -= std::max(1, damage);
    if (cell.hp <= 0) {
        Kill(object);   // a real gap: the next shot's target list no longer has it
        ++stats.barrierCellsDestroyed;
        Burst(object.Get<Transform>()->Center(), palette::BARRIER, 3, 120.0f, 0.3f);
        return;
    }
    object.Get<Renderable>()->color =
        palette::Mix(palette::BARRIER, palette::BARRIER_HURT, 1.0f - static_cast<float>(cell.hp) / static_cast<float>(cell.maxHp));
    Burst(impact, palette::BARRIER, 2, 90.0f, 0.2f);
}

void Game::DamageInvader(GameObject &object, int damage, Vec2 impact) {
    Invader &inv = *object.Get<Invader>();
    if (inv.dead) return;   // already dying this frame: no second death, score or drop
    inv.hp -= std::max(1, damage);
    inv.flash = 0.08f;
    const SDL_Color color = palette::TypeColor(inv.type);
    if (inv.hp > 0) {
        Burst(impact, color, 3, 150.0f, 0.22f);
        return;
    }
    inv.dead = true;
    Kill(object);
    formationAlive = std::max(0, formationAlive - 1);
    score += inv.points;
    ++stats.enemiesKilled;
    if (chargingId == object.Id()) chargingId = NO_OBJECT;
    const Vec2 center = object.Get<Transform>()->Center();
    SpawnEffect(center, {26.0f, 26.0f}, {0.0f, 0.0f}, palette::WithAlpha(palette::WHITE, 210), 0.14f, 360.0f);
    Burst(center, color, 10, 270.0f, 0.45f);
    MaybeDropPickup(center, cfg.pickupChanceOverride >= 0.0f ? cfg.pickupChanceOverride : Wave(wave).pickupChance);
}

void Game::HitPlayer(Vec2 impact) {
    if (!PlayerHittable()) return;
    const Vec2 center = PlayerBox().Center();
    if (protection > 0.0f) {
        // Protected: the shot is absorbed with a spark, no life is lost. This
        // is what keeps one burst of shots from costing several lives.
        ++stats.hitsWhileProtected;
        Burst(impact, palette::SHIELD, 4, 150.0f, 0.22f);
        return;
    }
    if (upgrades.ConsumeShield()) {
        ++stats.shieldBlocks;
        protection = cfg.shieldProtection;
        Burst(center, palette::SHIELD, 16, 260.0f, 0.45f);
        return;
    }
    --lives;
    ++stats.livesLost;
    protection = cfg.downTime + cfg.respawnProtection;
    dashRemaining = 0.0f;
    // The engine's RespawnEvents takes it from here: it counts the death and
    // raises "spawn" cfg.downTime seconds later on the game timeline (so a
    // pause holds it), and the spawn puts the turret back on its SpawnPoint.
    wrecked = gameEvents.Raise(Event(engine::events::DEATH, engine::PRIORITY_HIGH).Object("object", playerId).Text("cause", "shot")) != 0;
    SpawnEffect(center, {40.0f, 40.0f}, {0.0f, 0.0f}, palette::WithAlpha(palette::WHITE, 230), 0.2f, 420.0f);
    Burst(center, palette::PLAYER, 18, 320.0f, 0.8f);
    if (lives <= 0) {
        lives = 0;
        EnterDefeat(DefeatReason::Lives);
    }
}

// --- pickups -------------------------------------------------------------------

void Game::MaybeDropPickup(Vec2 center, float chance) {
    if (!drops.Allows(budget.Live(Category::Pickup), cfg.drops)) return;
    if (Random01() >= chance) return;
    SpawnPickup(ChoosePickup(Random01(), upgrades, cfg.upgrades), center);
}

void Game::SpawnPickup(PickupKind kind, Vec2 center) {
    GameObject *o = Spawn(Category::Pickup, KIND_PICKUP);
    if (!o) return;
    o->Add<Transform>(center.x - PICKUP_SIZE * 0.5f, center.y - PICKUP_SIZE * 0.5f, PICKUP_SIZE, PICKUP_SIZE);
    o->Add<RigidBody>().velocity = {0.0f, cfg.pickupFallSpeed};
    o->Add<engine::Collider>(engine::Collider::Type::Trigger);
    Renderable &r = o->Add<Renderable>(palette::PickupColor(kind), LAYER_PICKUP);
    r.sprite = palette::PickupSprite(kind);
    o->Add<Pickup>().kind = kind;
    drops.OnDrop();
    ++stats.pickupsSpawned;
}

void Game::CollectPickups() {
    // Pickups are Trigger colliders and the turret is a mover (Transform +
    // RigidBody), so the engine's TriggerTracker reports the turret entering
    // one - once, on Enter. Pickups fall at 150 px/s, slowly enough that an
    // overlap test is all they need.
    const ObjectId me = playerId;
    const bool canCollect = PlayerHittable();
    const std::vector<engine::TriggerEvent> found =
        triggers.Update(world, [me, canCollect](const GameObject &o) { return canCollect && o.Id() == me; });
    for (const engine::TriggerEvent &e : found) {
        if (e.type != engine::TriggerEvent::Type::Enter) continue;
        GameObject *o = world.Find(e.trigger);
        Pickup *pk = o ? o->Get<Pickup>() : nullptr;
        if (!pk || pk->collected) continue;
        pk->collected = true;   // applied once, whatever the tracker says next frame
        const PickupKind kind = pk->kind;
        const Vec2 center = o->Get<Transform>()->Center();
        Kill(*o);
        score += upgrades.Apply(kind, cfg.upgrades);
        ++stats.pickupsCollected;
        Burst(center, palette::PickupColor(kind), 14, 240.0f, 0.5f);
    }
}

// --- effects, cleanup ------------------------------------------------------------

bool Game::SpawnEffect(Vec2 center, Vec2 size, Vec2 velocity, SDL_Color color, float life, float grow, int layer) {
    // Optional: only within the effects' own share of the pool, so an effect
    // can never take a slot a shot or an invader needs. When it is full, the
    // effect is simply skipped.
    GameObject *o = Spawn(Category::Effect, KIND_EFFECT);
    if (!o) {
        ++stats.effectsSkipped;
        return false;
    }
    o->Add<Transform>(center.x - size.x * 0.5f, center.y - size.y * 0.5f, size.x, size.y);
    o->Add<RigidBody>().velocity = velocity;
    o->Add<Renderable>(color, layer);
    Effect &e = o->Add<Effect>();
    e.life = std::max(0.01f, life);
    e.alpha = color.a;
    e.grow = grow;
    return true;
}

int Game::Burst(Vec2 center, SDL_Color color, int sparks, float speed, float life) {
    int made = 0;
    for (int i = 0; i < sparks; ++i) {
        const float a = FxRandom() * 2.0f * PI;
        const float s = speed * (0.35f + 0.65f * FxRandom());
        const float size = 4.0f + 5.0f * FxRandom();
        const float l = life * (0.6f + 0.4f * FxRandom());
        if (!SpawnEffect(center, {size, size}, {std::cos(a) * s, std::sin(a) * s}, color, l, -size / l * 0.6f)) break;
        ++made;
    }
    return made;
}

void Game::StepEffects(float dt) {
    if (dt <= 0.0f) return;
    world.Each<Transform, Effect, Renderable>([&](GameObject &o, Transform &t, Effect &e, Renderable &r) {
        e.age += dt;
        if (e.age >= e.life) {
            Kill(o);   // expired
            return;
        }
        r.color.a = static_cast<Uint8>(static_cast<float>(e.alpha) * (1.0f - e.age / e.life));
        if (e.grow != 0.0f) {
            const Vec2 c = t.Center();
            t.size.x = std::max(1.0f, t.size.x + e.grow * dt);
            t.size.y = std::max(1.0f, t.size.y + e.grow * dt);
            t.position = {c.x - t.size.x * 0.5f, c.y - t.size.y * 0.5f};
        }
    });
}

void Game::Cleanup() {
    world.Each<Transform, Projectile>([this](GameObject &o, Transform &t, Projectile &) {
        if (t.Bottom() < FIELD_TOP || t.Top() > FIELD_BOTTOM || t.Right() < FIELD_LEFT - 60.0f || t.Left() > FIELD_RIGHT + 60.0f) {
            Kill(o);   // off the field
        }
    });
    world.Each<Transform, Pickup>([this](GameObject &o, Transform &t, Pickup &) {
        if (t.Top() > FIELD_BOTTOM) {
            Kill(o);   // missed
            ++stats.pickupsMissed;
        }
    });
}

void Game::FlushWorld() {
    world.Flush();      // destroyed objects are deleted, their slots go back to the pools
    budget.OnFlush();   // ...and the budget's pending slots are free with them
}

// --- objects -----------------------------------------------------------------------

GameObject *Game::Spawn(Category category, const char *kind) {
    if (!budget.Room(category)) {
        budget.NoteRefused(category);
        return nullptr;
    }
    GameObject *o = world.TryCreate(kind);   // nullptr when the pool is full: no exception, no heap
    if (!o) {
        budget.NoteRefused(category);
        return nullptr;
    }
    budget.Acquire(category);
    return o;
}

void Game::Kill(GameObject &object) {
    if (object.IsDestroyed()) return;   // destroying twice must not release its budget twice
    world.Destroy(object.Id());         // deferred: deleted at the frame's Flush
    budget.Release(CategoryOfKind(object.Kind()));
}

ObjectId Game::SpawnShot(Team team, Vec2 center, Vec2 velocity, Vec2 size, int damage, bool formation, bool orb) {
    const bool mine = team == Team::Player;
    GameObject *o = Spawn(mine ? Category::PlayerShot : Category::EnemyShot, mine ? KIND_PLAYER_SHOT : KIND_ENEMY_SHOT);
    if (!o) {
        if (!mine) ++stats.enemyShotsRefused;
        return NO_OBJECT;
    }
    o->Add<Transform>(center.x - size.x * 0.5f, center.y - size.y * 0.5f, size.x, size.y);
    o->Add<RigidBody>().velocity = velocity;
    Renderable &r = o->Add<Renderable>(palette::PLAYER_SHOT, LAYER_SHOT);
    if (!mine) {
        if (orb) {
            r.sprite = sprite::ORB;
            r.color = palette::BOSS_ORB;
        } else {
            r.sprite = sprite::ENEMY_SHOT;
            r.frames = 2;
            r.frameWidth = 3;
            r.frameHeight = 8;
            r.frameMs = 90;
            r.color = formation ? palette::ENEMY_SHOT : palette::RAIN;
        }
    }
    Projectile &shot = o->Add<Projectile>();
    shot.team = team;
    shot.damage = damage;
    shot.prevCenter = center;
    shot.formation = formation;
    return o->Id();
}

bool Game::PlayerControllable() const {
    if (wrecked || !world.Find(playerId)) return false;
    return state == GameState::WaveIntro || state == GameState::Playing || state == GameState::WaveClear;
}

bool Game::PlayerHittable() const { return PlayerControllable(); }

float Game::Random01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
float Game::FxRandom() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(fxRng); }

Rect Game::PlayerBox() const {
    if (const GameObject *p = world.Find(playerId)) return RectOf(*p->Get<Transform>());
    return {(FIELD_LEFT + FIELD_RIGHT) * 0.5f - PLAYER_W * 0.5f, PLAYER_Y, PLAYER_W, PLAYER_H};
}

float Game::DashCooldownFraction() const { return cfg.dashCooldown > 0.0f ? dashCooldown / cfg.dashCooldown : 0.0f; }
float Game::StrafeCooldownFraction() const { return cfg.strafeCooldown > 0.0f ? strafeCooldown / cfg.strafeCooldown : 0.0f; }

// --- scenario hooks ----------------------------------------------------------------

ObjectId Game::DebugSpawnProjectile(Team team, Vec2 center, Vec2 velocity, int damage) {
    const Vec2 size = team == Team::Player ? Vec2{cfg.shotW, cfg.shotH} : Vec2{cfg.enemyShotW, cfg.enemyShotH};
    return SpawnShot(team, center, velocity, size, damage, false, false);
}

ObjectId Game::DebugSpawnPickup(PickupKind kind, Vec2 center) {
    const size_t before = budget.Live(Category::Pickup);
    SpawnPickup(kind, center);
    if (budget.Live(Category::Pickup) == before) return NO_OBJECT;
    ObjectId newest = NO_OBJECT;
    world.Each<Pickup>([&newest](GameObject &o, Pickup &) { newest = std::max(newest, o.Id()); });
    return newest;
}

ObjectId Game::DebugSpawnInvader(EnemyType type, float x, float y, int column, int row) {
    GameObject *o = Spawn(Category::Invader, KIND_INVADER);
    if (!o) return NO_OBJECT;
    const EnemyStats st = StatsOf(type);
    o->Add<Transform>(x, y, INVADER_W, INVADER_H);
    Renderable &rd = o->Add<Renderable>(palette::TypeColor(type), LAYER_INVADER);
    rd.sprite = palette::TypeSprite(type);
    rd.frames = 2;
    rd.frameWidth = 12;
    rd.frameHeight = 8;
    Invader &inv = o->Add<Invader>();
    inv.type = type;
    inv.hp = inv.maxHp = st.hp;
    inv.points = st.points;
    inv.column = column;
    inv.row = row;
    ++formationTotal;
    ++formationAlive;
    return o->Id();
}

void Game::DebugKillAllInvaders(bool award) {
    world.Each<Transform, Invader>([&](GameObject &o, Transform &t, Invader &inv) {
        if (inv.dead) return;
        if (award) {
            DamageInvader(o, inv.hp, t.Center());
        } else {
            inv.dead = true;
            Kill(o);
        }
    });
    formationAlive = 0;
}

void Game::DebugShiftFormation(float dx, float dy) {
    world.Each<Transform, Invader>([dx, dy](GameObject &, Transform &t, Invader &inv) {
        if (inv.dead) return;
        t.position.x += dx;
        t.position.y += dy;
    });
}

void Game::DebugSetPlayerX(float x) {
    GameObject *p = world.Find(playerId);
    if (!p) return;
    Transform &t = *p->Get<Transform>();
    t.position.x = std::clamp(x, FIELD_LEFT, FIELD_RIGHT - t.size.x);
    playerPrev = RectOf(t);
    ClampPlayer();
}

int Game::DebugExplosion(Vec2 center, int sparks) { return Burst(center, palette::WHITE, sparks, 220.0f, 0.6f); }

} // namespace si
