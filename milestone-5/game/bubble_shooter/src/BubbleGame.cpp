#include "BubbleGame.hpp"

#include "engine/Systems.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace bubble {

namespace {

constexpr float DEG = 3.14159265358979f / 180.0f;
constexpr float CEILING_THICKNESS = 26.0f;
constexpr float WALL_THICKNESS = 14.0f;
constexpr float FX_REMOVE_BELOW = 1180.0f;   // an effect that fell this far is gone

// The one level: a fixed template of specials, coloured from the seed.
//   '.' a colour   '#' armored   '*' bomb
const char *const LEVEL_TEMPLATE[] = {
    "............",
    "..#.....#..",
    "...*....*...",
    ".#...#...#.",
    "............",
    "....*.*....",
};

const SDL_Color WHITE{255, 255, 255, 255};
const SDL_Color GOLD{255, 215, 90, 255};
const SDL_Color GREY{170, 176, 190, 255};
const SDL_Color ORANGE{255, 150, 60, 255};
const SDL_Color CYAN{110, 230, 255, 255};
const SDL_Color RED{255, 95, 95, 255};

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

} // namespace

std::vector<engine::KeyBinding> GameKeyBindings() {
    return {
        {SDL_SCANCODE_LEFT, button::AimLeft},   {SDL_SCANCODE_RIGHT, button::AimRight},
        {SDL_SCANCODE_SPACE, button::Fire},     {SDL_SCANCODE_P, button::Pause},
        {SDL_SCANCODE_R, button::Restart},      {SDL_SCANCODE_ESCAPE, button::Quit},
        {SDL_SCANCODE_TAB, button::Stats},
    };
}

bool ReserveComponentPools() {
    // Once per process: TypePools are process-wide, and the engine refuses to
    // swap one while its components are alive.
    static const bool reserved = [] {
        bool ok = true;
        ok = engine::ReservePool<engine::Transform>(TRANSFORM_POOL) && ok;
        ok = engine::ReservePool<engine::Renderable>(RENDERABLE_POOL) && ok;
        ok = engine::ReservePool<engine::RigidBody>(RIGIDBODY_POOL) && ok;
        ok = engine::ReservePool<engine::InputState>(INPUTSTATE_POOL) && ok;
        ok = engine::ReservePool<Bubble>(BUBBLE_POOL) && ok;
        ok = engine::ReservePool<Projectile>(PROJECTILE_POOL) && ok;
        ok = engine::ReservePool<Launcher>(LAUNCHER_POOL) && ok;
        ok = engine::ReservePool<Fx>(FX_POOL) && ok;
        return ok;
    }();
    return reserved;
}

// --- construction ------------------------------------------------------------------

BubbleGame::BubbleGame(engine::Timeline &timeline, GameConfig cfg)
    : clock(timeline),
      config(std::move(cfg)),
      board(world),
      events(&timeline),
      input(events, GameKeyBindings()),
      chords(events, CHORD_WINDOW_SECONDS),
      rng(config.seed),
      fxRng(config.seed ^ 0x9E3779B9u) {
    if (config.secondsPerTic > 0.0) events.SetSecondsPerTic(config.secondsPerTic);

    // Pools first, before a single object exists. Both GameObject pools are
    // hard limits (no heap overflow): TryCreate gives nullptr when full.
    ReserveComponentPools();
    world.ReserveObjects(config.boardObjectCapacity, /*overflowToHeap=*/false);
    fx.ReserveObjects(config.fxObjectCapacity, /*overflowToHeap=*/false);

    // LEFT and RIGHT each aim; pressed together within the window they are
    // the precision chord. With presses on, keys in no chord (SPACE, P, R,
    // ESC) raise their "press" at once, and the chord keys' own presses wait
    // one window and are cancelled if the chord completes.
    chords.Add(PRECISION_CHORD, {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT});
    chords.SetPresses(true);

    handlers.push_back(events.Register(engine::events::INPUT, [this](const engine::Event &e) {
        engine::GameObject *launcher = world.Find(launcherId);
        if (!launcher) return;
        engine::InputState &state = *launcher->Get<engine::InputState>();
        const uint32_t before = state.buttons;
        engine::InputEvents::Apply(e, state);   // the held buttons after this change
        const int64_t key = e.GetInt("key");
        if (e.GetBool("down") && (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT)) {
            const uint32_t other = key == SDL_SCANCODE_LEFT ? button::AimRight : button::AimLeft;
            // The first key of a possible chord: remember the aim, so a chord
            // can take back the turning its first key did while it waited.
            if (!(before & other)) aimBeforeChord = Aim();
        }
    }));
    handlers.push_back(events.Register(engine::events::PRESS, [this](const engine::Event &e) {
        switch (static_cast<SDL_Scancode>(e.GetInt("key"))) {
        case SDL_SCANCODE_SPACE: commands.fire = true; break;
        case SDL_SCANCODE_P: commands.pause = true; break;
        case SDL_SCANCODE_R: commands.restart = true; break;
        case SDL_SCANCODE_ESCAPE: commands.quit = true; break;
        case SDL_SCANCODE_TAB: commands.stats = true; break;
        default: break;   // LEFT/RIGHT: aiming is held, so their single presses do nothing
        }
    }));
    handlers.push_back(events.Register(engine::events::CHORD, [this](const engine::Event &e) {
        if (e.GetText("name") == PRECISION_CHORD) commands.precision = true;
    }));

    MakeStaticObjects();
    ResetLevel();
    if (config.showIntro) phase = Phase::Intro;   // the rules card first
}

void BubbleGame::MakeStaticObjects() {
    auto box = [&](const char *kind, float x, float y, float w, float h, SDL_Color color, int layer) {
        engine::GameObject &o = world.Create(kind);   // the pool is empty here: cannot fail
        o.Add<engine::Transform>(x, y, w, h);
        o.Add<engine::Renderable>(color, layer);
        return o.Id();
    };
    const float height = BOARD_BOTTOM - BOARD_TOP;
    box("board", BOARD_LEFT, BOARD_TOP, BOARD_WIDTH, height, SDL_Color{16, 22, 44, 255}, -10);
    box("launch-zone", BOARD_LEFT, DANGER_Y, BOARD_WIDTH, BOARD_BOTTOM - DANGER_Y, SDL_Color{70, 18, 34, 150}, -9);
    box("wall", BOARD_LEFT - WALL_THICKNESS, BOARD_TOP - CEILING_THICKNESS, WALL_THICKNESS,
        height + CEILING_THICKNESS, SDL_Color{96, 108, 140, 255}, 0);
    box("wall", BOARD_RIGHT, BOARD_TOP - CEILING_THICKNESS, WALL_THICKNESS, height + CEILING_THICKNESS,
        SDL_Color{96, 108, 140, 255}, 0);
    ceilingId = box("ceiling", BOARD_LEFT - WALL_THICKNESS, BOARD_TOP - CEILING_THICKNESS,
                    BOARD_WIDTH + 2.0f * WALL_THICKNESS, CEILING_THICKNESS, SDL_Color{120, 132, 168, 255}, 1);
    box("danger-line", BOARD_LEFT, DANGER_Y - 2.0f, BOARD_WIDTH, 4.0f, SDL_Color{240, 70, 80, 255}, 2);

    engine::GameObject &launcher = world.Create("launcher");
    launcher.Add<engine::Transform>(LAUNCHER_X - 40.0f, LAUNCHER_Y - 40.0f, 80.0f, 80.0f);
    launcher.Add<engine::InputState>();   // filled by the input events, read by UpdateAim
    launcher.Add<Launcher>();
    launcherId = launcher.Id();
}

void BubbleGame::BuildLevel() {
    if (!config.layout.empty()) {
        levelBuilt = board.Load(config.layout);
    } else {
        levelBuilt = true;
        std::mt19937 levelRng(config.seed * 2654435761u + 17u);
        const HexGrid &grid = board.Grid();
        const int rows = static_cast<int>(sizeof(LEVEL_TEMPLATE) / sizeof(LEVEL_TEMPLATE[0]));
        for (int r = 0; r < rows && levelBuilt; ++r) {
            for (int c = 0; c < grid.ColsInRow(r) && levelBuilt; ++c) {
                const char ch = LEVEL_TEMPLATE[r][c];
                const Cell cell{r, c};
                engine::GameObject *made = nullptr;
                if (ch == '#') {
                    made = board.Spawn(cell, BubbleKind::Armored, 0, ARMOR_HP);
                } else if (ch == '*') {
                    made = board.Spawn(cell, BubbleKind::Bomb, 0, 0);
                } else {
                    // Clumps: often take the colour of a neighbour placed already
                    // (left, or the row above), so the level has groups to find.
                    std::vector<int> near;
                    for (const Cell &n : grid.NeighborCandidates(cell)) {
                        if (n.row > r || (n.row == r && n.col > c)) continue;
                        const Bubble *b = board.At(n);
                        if (b && b->kind == BubbleKind::Normal) near.push_back(b->color);
                    }
                    int color = static_cast<int>(levelRng() % COLOR_COUNT);
                    if (!near.empty() && levelRng() % 100 < 55) color = near[levelRng() % near.size()];
                    made = board.Spawn(cell, BubbleKind::Normal, color, 0);
                }
                levelBuilt = made != nullptr;
            }
        }
        // Every one of the four colours starts on the board.
        std::vector<int> present = board.ColorsPresent();
        int fix = 0;
        for (int color = 0; color < COLOR_COUNT && levelBuilt; ++color) {
            if (std::find(present.begin(), present.end(), color) != present.end()) continue;
            for (const Cell &c : board.OccupiedCells()) {
                Bubble *b = board.At(c);
                if (b && b->kind == BubbleKind::Normal && fix++ % 7 == 0) {
                    b->color = color;
                    break;
                }
            }
        }
    }
    if (!levelBuilt) {
        status = "level incomplete: the board's object pool is full";
        Log(status);
    }
    current = Roll();
    next = Roll();
    SyncTransforms();
}

// --- the frame --------------------------------------------------------------------------

void BubbleGame::Frame(float dt, const std::function<bool(SDL_Scancode)> &isDown) {
    commands = Commands{};
    input.Update(launcherId, isDown);   // a key went down or up: an "input" event each
    events.Handle();                    // input: held buttons; ChordEvents raises chord/press
    events.Handle();                    // the chord and press events, the same frame
    if (chordLockout && !(HeldButtons() & (button::AimLeft | button::AimRight))) chordLockout = false;
    ApplyCommands();
    Simulate(Paused() ? 0.0f : dt);
}

void BubbleGame::ApplyCommands() {
    // One fixed order, so keys pressed in the same frame always mean the
    // same thing: quitting or restarting replaces everything else, and a
    // pause toggle swallows that frame's precision and fire.
    const Commands c = commands;
    commands = Commands{};
    if (c.quit) {
        quitRequested = true;
        return;
    }
    if (c.stats) showStats = !showStats;   // display only: works in every phase, changes no play
    if (phase == Phase::Intro) {
        // On the rules card only SPACE (start) and ESC act. The SPACE press
        // that starts the game does not also fire.
        if (c.fire) StartFromIntro();
        return;
    }
    if (c.restart) {
        Restart();
        return;
    }
    // P toggles the pause; while paused, SPACE resumes too (the pause card
    // says so) - and that press never also fires.
    if (c.pause || (c.fire && Paused() && phase == Phase::Playing)) {
        TogglePause();
        return;
    }
    if (c.precision) OnPrecisionChord();
    if (c.fire) Fire();
}

void BubbleGame::Simulate(float dt) {
    if (Paused()) dt = 0.0f;
    if (dt > 0.0f) {
        UpdateAim(dt);
        UpdatePrecision(dt);
        UpdateDescent(dt);
        UpdateProjectile(dt);
        UpdateEffects(dt);
        UpdateFeedback(dt);
    }
    SyncTransforms();
    CheckDefeat();
    // Deferred destruction ends here: every pointer taken this frame is
    // finished with, so the destroyed objects' slots go back to their pools.
    world.Flush();
    fx.Flush();
}

// --- input-driven actions ------------------------------------------------------------------

uint32_t BubbleGame::HeldButtons() const {
    const engine::GameObject *launcher = world.Find(launcherId);
    const engine::InputState *state = launcher ? launcher->Get<engine::InputState>() : nullptr;
    return state ? state->buttons : 0u;
}

float BubbleGame::Aim() const {
    const engine::GameObject *launcher = world.Find(launcherId);
    return launcher ? launcher->Get<Launcher>()->angle : 0.0f;
}

void BubbleGame::SetAim(float radians) {
    engine::GameObject *launcher = world.Find(launcherId);
    if (!launcher) return;
    launcher->Get<Launcher>()->angle = std::clamp(radians, -MAX_AIM_DEGREES * DEG, MAX_AIM_DEGREES * DEG);
}

void BubbleGame::UpdateAim(float dt) {
    engine::GameObject *object = world.Find(launcherId);
    if (!object) return;
    Launcher &launcher = *object->Get<Launcher>();
    const uint32_t held = HeldButtons();
    const int direction = ((held & button::AimRight) ? 1 : 0) - ((held & button::AimLeft) ? 1 : 0);
    if (phase != Phase::Playing || direction == 0) {   // both held cancel out
        launcher.holdSeconds = 0.0f;
        launcher.holdDirection = 0;
        return;
    }
    if (direction != launcher.holdDirection) {
        launcher.holdDirection = direction;
        launcher.holdSeconds = 0.0f;
    }
    launcher.holdSeconds += dt;
    const float ramp = std::min(1.0f, launcher.holdSeconds / AIM_RAMP_SECONDS);
    const float speed = Lerp(AIM_SPEED_MIN_DEG, AIM_SPEED_MAX_DEG, ramp) * DEG;
    SetAim(launcher.angle + static_cast<float>(direction) * speed * dt);
}

bool BubbleGame::StartFromIntro() {
    if (phase != Phase::Intro) return false;
    phase = Phase::Playing;
    Log("started");
    return true;
}

bool BubbleGame::Fire() {
    if (phase != Phase::Playing || Paused() || ShotInFlight() || board.Count() == 0) return false;
    // Allocation first: if the hard-limited pool is full nothing else changes -
    // the queue, the score and the combo stay exactly as they were.
    engine::GameObject *shot = world.TryCreate("projectile");
    if (!shot) {
        ++fireRefused;
        status = "launcher jammed: board object pool full";
        Say("JAMMED", engine::Vec2{LAUNCHER_X, DANGER_Y - 60.0f}, RED);
        Log(status);
        return false;
    }
    const engine::Vec2 start{LAUNCHER_X, LAUNCHER_Y};
    shot->Add<engine::Transform>(start.x - BUBBLE_RADIUS, start.y - BUBBLE_RADIUS, BUBBLE_DIAMETER, BUBBLE_DIAMETER);
    shot->Add<engine::Renderable>(WHITE, 6).sprite = SpriteFor(current);
    shot->Add<Projectile>(current, start, AimDirection(Aim()), SHOT_SPEED);
    projectileId = shot->Id();
    ++shotsFired;
    current = next;
    next = Roll();
    return true;
}

bool BubbleGame::TogglePause() {
    if (phase != Phase::Playing) return false;
    if (clock.IsPaused()) {
        clock.Unpause();
        Log("resumed");
    } else {
        clock.Pause();   // the engine's frame delta from this timeline is now 0
        Log("paused");
    }
    return true;
}

void BubbleGame::PauseForFocusLoss() {
    // SDL releases every key when the window loses focus; the input events
    // report those releases. Until both aim keys are up again no chord counts.
    chordLockout = true;
    if (phase == Phase::Playing && !clock.IsPaused()) {
        clock.Pause();
        Log("paused: the window lost focus");
    }
}

void BubbleGame::OnPrecisionChord() {
    // The chord replaces its keys' own action. Their presses were already
    // cancelled by ChordEvents; their turning is taken back here.
    if (phase == Phase::Playing && !Paused() && !chordLockout) SetAim(aimBeforeChord);
    TryActivatePrecision();
}

bool BubbleGame::TryActivatePrecision() {
    const char *why = nullptr;
    if (phase == Phase::Intro) why = "the game has not started";
    else if (phase != Phase::Playing) why = "the game is over";
    else if (Paused()) why = "paused";
    else if (chordLockout) why = "release LEFT and RIGHT first";
    else if (precision == PrecisionState::Active) why = "already active";
    else if (precision == PrecisionState::Cooldown) why = "recharging";
    if (why) {
        // Rejected: no charge used, no duration restarted, nothing changed.
        ++precisionRejections;
        char line[96];
        std::snprintf(line, sizeof line, "precision rejected: %s", why);
        Log(line);
        if (phase == Phase::Playing && !Paused()) Say("NOT READY", engine::Vec2{LAUNCHER_X, DANGER_Y - 60.0f}, GREY, 0.8f);
        return false;
    }
    precision = PrecisionState::Active;
    precisionRemaining = PRECISION_DURATION;
    ++precisionActivations;
    Say("PRECISION", engine::Vec2{LAUNCHER_X, DANGER_Y - 60.0f}, CYAN);
    Log("precision on");
    return true;
}

void BubbleGame::Restart() {
    ++restarts;
    ResetLevel();
    Log("restarted");
}

void BubbleGame::ResetLevel() {
    // Every bubble and the shot in flight go, and Flush() runs now so their
    // pool slots are free before the new board takes them. The static pieces
    // (walls, launcher) stay.
    world.DestroyIf([](const engine::GameObject &o) { return o.Kind() == "bubble" || o.Kind() == "projectile"; });
    world.Flush();
    fx.DestroyIf([](const engine::GameObject &) { return true; });
    fx.Flush();
    board.Reset();
    projectileId = engine::NO_OBJECT;

    phase = Phase::Playing;
    commands = Commands{};
    quitRequested = false;
    score = combo = bestCombo = shotsFired = shotSerial = 0;
    lastShot = ShotReport{};
    rng.seed(config.seed);   // the same level and the same shot sequence: a true retry
    fxRng.seed(config.seed ^ 0x9E3779B9u);
    descentPeriod = config.descentPeriod;
    descentTimer = descentPeriod;
    descents = 0;
    offset = 0.0f;
    layout = Layout{};
    precision = PrecisionState::Ready;
    precisionRemaining = precisionCooldown = 0.0f;
    precisionActivations = precisionRejections = 0;
    if (engine::GameObject *object = world.Find(launcherId)) {
        Launcher &launcher = *object->Get<Launcher>();
        launcher = Launcher{};
        aimBeforeChord = 0.0f;
    }
    // Keys still held through a restart must not complete a stale chord.
    chordLockout = (HeldButtons() & (button::AimLeft | button::AimRight)) != 0;
    feedback = {};
    feedbackNext = 0;
    status.clear();
    if (clock.IsPaused()) clock.Unpause();
    BuildLevel();
}

// --- timers ------------------------------------------------------------------------------

void BubbleGame::UpdatePrecision(float dt) {
    if (precision == PrecisionState::Active) {
        precisionRemaining -= dt;
        if (precisionRemaining <= 0.0f) {
            precision = PrecisionState::Cooldown;
            precisionCooldown = PRECISION_COOLDOWN + precisionRemaining;   // carry the overshoot
            precisionRemaining = 0.0f;
            Log("precision off; recharging");
        }
    } else if (precision == PrecisionState::Cooldown) {
        precisionCooldown -= dt;
        if (precisionCooldown <= 0.0f) {
            precision = PrecisionState::Ready;
            precisionCooldown = 0.0f;
            Say("PRECISION READY", engine::Vec2{LAUNCHER_X, DANGER_Y - 60.0f}, CYAN, 0.9f);
            Log("precision ready");
        }
    }
}

float BubbleGame::DescentRate() const { return precision == PrecisionState::Active ? PRECISION_DESCENT_RATE : 1.0f; }

void BubbleGame::UpdateDescent(float dt) {
    if (phase == Phase::Playing) {
        descentTimer -= dt * DescentRate();
        while (descentTimer <= 0.0f) {
            ++descents;
            descentPeriod = std::max(config.descentPeriodMin, descentPeriod - config.descentPeriodStep);
            descentTimer += descentPeriod;
            Say("THE BOARD DROPS", engine::Vec2{960.0f, BOARD_TOP + offset + 40.0f}, ORANGE);
            Log("descent " + std::to_string(descents));
        }
    }
    // The board slides down one row per descent. The ceiling, every cell,
    // the collision geometry and the defeat check all read this one offset.
    const float target = static_cast<float>(descents) * ROW_HEIGHT;
    if (offset < target) offset = std::min(target, offset + ROW_HEIGHT / DESCENT_ANIM_SECONDS * dt);
    layout.ceilingY = BOARD_TOP + offset;
}

float BubbleGame::RowsToDanger() const {
    if (board.Count() == 0) return 99.0f;
    return (DANGER_Y - board.LowestBottom(layout)) / ROW_HEIGHT;
}

// --- the shot ------------------------------------------------------------------------------

void BubbleGame::UpdateProjectile(float dt) {
    if (!ShotInFlight()) return;
    engine::GameObject *object = world.Find(projectileId);
    if (!object) {
        projectileId = engine::NO_OBJECT;
        return;
    }
    Projectile &shot = *object->Get<Projectile>();
    SweepLimits limits;
    limits.distance = shot.speed * dt;
    const SweepResult step = Sweep(board, layout, shot.center, shot.direction, limits);
    shot.center = step.position;
    shot.direction = step.direction;
    shot.bounces += step.bounces;
    shot.traveled += step.traveled;
    if (step.stop == SweepResult::Stop::Bubble || step.stop == SweepResult::Stop::Ceiling) ResolveShot(step);
}

void BubbleGame::ResolveShot(const SweepResult &hit) {
    engine::GameObject *object = world.Find(projectileId);
    if (!object) return;
    const ShotType type = object->Get<Projectile>()->type;
    const HexGrid &grid = board.Grid();

    ShotReport report;
    report.serial = ++shotSerial;
    report.bombShot = type.bomb;
    report.where = hit.position;

    std::optional<Cell> hitCell;
    if (hit.stop == SweepResult::Stop::Bubble) hitCell = hit.cell;
    const Bubble *touched = hitCell ? board.At(*hitCell) : nullptr;
    report.directBomb = touched && touched->kind == BubbleKind::Bomb;
    report.directArmor = touched && touched->kind == BubbleKind::Armored;
    const std::optional<Cell> cell = ChooseAttachCell(board, layout, hit.position, hitCell);

    std::set<Cell> popped, blasted, shattered;
    int cracked = 0;
    if (type.bomb) {
        // A bomb shot never attaches: it blasts where it lands, and whatever it touched.
        DestroyProjectile();
        const Cell center = cell ? *cell : grid.Nearest(hit.position, layout);
        report.attached = center;
        std::vector<Cell> fuses;
        auto direct = [&](Cell c) {
            const Bubble *b = board.At(c);
            if (!b) return;
            if (b->kind == BubbleKind::Bomb) fuses.push_back(c);
            else blasted.insert(c);
        };
        if (hitCell) direct(*hitCell);
        direct(center);
        const BlastResult blast = ChainBlast(board, fuses, {center});
        blasted.insert(blast.removed.begin(), blast.removed.end());
        report.bombs = blast.bombsExploded;
        BlastFx(grid.Center(center, layout));
    } else if (!cell) {
        // No legal cell anywhere near (a full neighbourhood at the edge of the
        // grid): the shot fizzles. Nothing is overwritten, nothing scores.
        report.fizzled = true;
        DestroyProjectile();
    } else {
        // The projectile object becomes the attached bubble: no new allocation,
        // so attaching can never fail for lack of a pool slot.
        object->Remove<Projectile>();
        object->SetKind("bubble");
        object->Add<Bubble>(BubbleKind::Normal, type.color, 0, *cell);
        board.Place(*cell, object->Id());
        projectileId = engine::NO_OBJECT;
        report.attached = *cell;

        std::vector<Cell> fuses;
        std::set<Cell> armorHits;
        if (report.directBomb) fuses.push_back(*hitCell);
        if (report.directArmor) armorHits.insert(*hitCell);
        const std::vector<Cell> group = SameColorGroup(board, *cell);
        if (static_cast<int>(group.size()) >= MATCH_SIZE) {
            popped.insert(group.begin(), group.end());
            // Specials next to the popped group: bombs are set off, armor is hit.
            for (const Cell &c : group) {
                Cell around[6];
                const int n = grid.Neighbors(c, around);
                for (int i = 0; i < n; ++i) {
                    const Bubble *b = board.At(around[i]);
                    if (!b || popped.count(around[i])) continue;
                    if (b->kind == BubbleKind::Bomb) fuses.push_back(around[i]);
                    if (b->kind == BubbleKind::Armored) armorHits.insert(around[i]);
                }
            }
        }
        if (!fuses.empty()) {
            const BlastResult blast = ChainBlast(board, fuses);
            report.bombs = blast.bombsExploded;
            for (const Cell &c : blast.removed) {
                if (!popped.count(c)) blasted.insert(c);
            }
            for (const Cell &c : fuses) BlastFx(grid.Center(c, layout));
        }
        // At most one point of armor per armored bubble per shot; a blast
        // destroys armor outright, so a blasted one is not damaged twice.
        for (const Cell &c : armorHits) {
            if (blasted.count(c)) continue;
            Bubble *armored = board.At(c);
            if (!armored) continue;
            if (--armored->armor <= 0) shattered.insert(c);
            else ++cracked;
        }
    }

    // Remove each affected bubble exactly once.
    for (const Cell &c : popped) {
        PopFx(grid.Center(c, layout), ColorOf(board.At(c)->color));
        board.Remove(c);
    }
    for (const Cell &c : blasted) {
        const Bubble *b = board.At(c);
        if (!b) continue;
        const engine::Vec2 at = grid.Center(c, layout);
        if (b->kind == BubbleKind::Normal) PopFx(at, ColorOf(b->color));
        else ShatterFx(at);
        board.Remove(c);
    }
    for (const Cell &c : shattered) {
        ShatterFx(grid.Center(c, layout));
        board.Remove(c);
    }
    // Then, with every removal of this shot done, whatever no longer hangs
    // from the ceiling falls. Falling bubbles become effects: they leave the
    // grid, so they no longer count for matching or for the danger line.
    for (const Cell &c : FloatingCells(board)) {
        const Bubble *b = board.At(c);
        DropFx(grid.Center(c, layout), SpriteFor(b->kind, b->color, b->armor));
        board.Remove(c);
        ++report.dropped;
    }
    report.popped = static_cast<int>(popped.size());
    report.blasted = static_cast<int>(blasted.size());
    report.shattered = static_cast<int>(shattered.size());
    report.cracked = cracked;

    const int comboBefore = combo;
    ScoreShot(report, combo);
    bestCombo = std::max(bestCombo, combo);
    score += report.points;
    lastShot = report;

    // Shot feedback, near where it landed.
    char text[48];
    engine::Vec2 at = report.attached.Valid() ? grid.Center(report.attached, layout) : hit.position;
    if (report.points > 0) {
        if (report.multiplier > 1) std::snprintf(text, sizeof text, "+%d  x%d", report.points, report.multiplier);
        else std::snprintf(text, sizeof text, "+%d", report.points);
        Say(text, at, GOLD);
        at.y += 26.0f;
    }
    if (report.bombs > 0) {
        std::snprintf(text, sizeof text, report.bombs > 1 ? "CHAIN x%d" : "BOOM", report.bombs);
        Say(text, at, ORANGE);
        at.y += 26.0f;
    }
    if (report.shattered > 0) { Say("SHATTER", at, GREY); at.y += 26.0f; }
    else if (report.cracked > 0) { Say("CRACK", at, GREY); at.y += 26.0f; }
    if (report.dropped > 0) {
        std::snprintf(text, sizeof text, "DROP %d", report.dropped);
        Say(text, at, CYAN);
    }
    if (report.fizzled) Say("FIZZLE", at, GREY);
    else if (report.Removed() == 0) Say(comboBefore > 0 ? "COMBO LOST" : "NO MATCH", at, GREY, 0.8f);

    char line[200];
    std::snprintf(line, sizeof line,
                  "shot %d %s: cell (%d,%d) popped %d blasted %d bombs %d cracked %d shattered %d dropped %d"
                  " -> %d x%d = %d, combo %d, score %d",
                  report.serial, type.bomb ? "bomb" : "colour", report.attached.row, report.attached.col, report.popped,
                  report.blasted, report.bombs, report.cracked, report.shattered, report.dropped, report.basePoints,
                  report.multiplier, report.points, combo, score);
    Log(line);

    if (board.Count() == 0) Win();
    else RefreshQueue();
}

void BubbleGame::DestroyProjectile() {
    if (projectileId != engine::NO_OBJECT) world.Destroy(projectileId);   // the slot returns at Flush
    projectileId = engine::NO_OBJECT;
}

void BubbleGame::CheckDefeat() {
    if (phase != Phase::Playing || board.Count() == 0) return;
    if (board.LowestBottom(layout) >= DANGER_Y) Lose("the bubbles reached the danger line");
}

void BubbleGame::Win() {
    phase = Phase::Won;
    score += CLEAR_BONUS;   // the victory overlay says so; no floating message under it
    DestroyProjectile();
    Log("victory, score " + std::to_string(score));
}

void BubbleGame::Lose(const char *why) {
    phase = Phase::Lost;
    DestroyProjectile();
    Log(std::string("defeat: ") + why + ", score " + std::to_string(score));
}

// --- the shot queue --------------------------------------------------------------------------

bool BubbleGame::Valid(ShotType shot) const {
    const std::vector<int> colors = board.ColorsPresent();
    if (shot.bomb) return colors.empty();   // bomb shots only while no colour is left
    return std::find(colors.begin(), colors.end(), shot.color) != colors.end();
}

ShotType BubbleGame::Roll() {
    // Only colours still on the board. A board of nothing but armored and
    // bomb bubbles has none, and gets bomb shots, so it can always be cleared.
    const std::vector<int> colors = board.ColorsPresent();
    if (colors.empty()) return ShotType::Bomb();
    return ShotType::Color(colors[rng() % colors.size()]);
}

void BubbleGame::RefreshQueue() {
    // A queued colour that left the board is replaced, current first.
    if (!Valid(current)) current = Roll();
    if (!Valid(next)) next = Roll();
}

int BubbleGame::ComboMultiplier() const { return std::max(1, std::min(combo, COMBO_MULTIPLIER_CAP)); }

void ScoreShot(ShotReport &report, int &combo) {
    report.basePoints = report.popped * POINTS_POP + report.blasted * POINTS_BLAST +
                        report.shattered * POINTS_SHATTER + report.dropped * POINTS_DROP;
    if (report.Removed() > 0) {
        ++combo;
        report.multiplier = std::min(combo, COMBO_MULTIPLIER_CAP);
    } else {
        combo = 0;
        report.multiplier = 0;
    }
    report.points = report.basePoints * report.multiplier;
    report.comboAfter = combo;
}

// --- the aiming guide: the projectile's own sweep ---------------------------------------------

Guide BubbleGame::ComputeGuide() const {
    Guide guide;
    guide.extended = precision == PrecisionState::Active;
    SweepLimits limits;
    limits.distance = guide.extended ? PRECISION_GUIDE_LENGTH : GUIDE_LENGTH;
    limits.maxBounces = guide.extended ? PRECISION_GUIDE_BOUNCES : GUIDE_BOUNCES;
    guide.sweep = Sweep(board, layout, engine::Vec2{LAUNCHER_X, LAUNCHER_Y}, AimDirection(Aim()), limits, &guide.path);
    const bool stopped = guide.sweep.stop == SweepResult::Stop::Bubble || guide.sweep.stop == SweepResult::Stop::Ceiling;
    if (guide.extended && stopped) {
        std::optional<Cell> hitCell;
        if (guide.sweep.stop == SweepResult::Stop::Bubble) hitCell = guide.sweep.cell;
        guide.landing = ChooseAttachCell(board, layout, guide.sweep.position, hitCell);
    }
    return guide;
}

// --- effects (optional, from their own hard-limited pool) ---------------------------------------

engine::GameObject *BubbleGame::SpawnFx(engine::Vec2 center, float size, const char *sprite, SDL_Color color, int layer) {
    if (!config.effects) return nullptr;
    engine::GameObject *o = fx.TryCreate("fx");
    if (!o) {   // the effects pool is full: skip this effect, the game is unaffected
        ++fxSkipped;
        return nullptr;
    }
    o->Add<engine::Transform>(center.x - size * 0.5f, center.y - size * 0.5f, size, size);
    o->Add<engine::Renderable>(color, layer).sprite = sprite;
    return o;
}

void BubbleGame::PopFx(engine::Vec2 center, SDL_Color color) {
    if (engine::GameObject *ring = SpawnFx(center, BUBBLE_DIAMETER, "fx_ring", color, 3)) {
        ring->Add<Fx>(Fx::Type::Ring, 0.30f, BUBBLE_DIAMETER, BUBBLE_DIAMETER * 1.8f, 230);
    }
    for (int i = 0; i < 3; ++i) {
        engine::GameObject *shard = SpawnFx(center, 16.0f, "fx_shard", color, 2);
        if (!shard) return;
        shard->Add<Fx>(Fx::Type::Shard, 0.55f, 16.0f, 6.0f);
        engine::RigidBody &body = shard->Add<engine::RigidBody>();
        const float a = static_cast<float>(fxRng() % 360) * DEG;
        const float speed = 160.0f + static_cast<float>(fxRng() % 160);
        body.velocity = {std::cos(a) * speed, std::sin(a) * speed - 180.0f};
        body.gravity = true;
    }
}

void BubbleGame::BlastFx(engine::Vec2 center) {
    if (engine::GameObject *flash = SpawnFx(center, 80.0f, "fx_flash", ORANGE, 4)) {
        flash->Add<Fx>(Fx::Type::Flash, 0.42f, 80.0f, 230.0f, 240);
    }
}

void BubbleGame::ShatterFx(engine::Vec2 center) {
    if (engine::GameObject *ring = SpawnFx(center, BUBBLE_DIAMETER, "fx_ring", GREY, 3)) {
        ring->Add<Fx>(Fx::Type::Ring, 0.35f, BUBBLE_DIAMETER, BUBBLE_DIAMETER * 1.6f, 220);
    }
    for (int i = 0; i < 4; ++i) {
        engine::GameObject *shard = SpawnFx(center, 14.0f, "fx_shard", GREY, 2);
        if (!shard) return;
        shard->Add<Fx>(Fx::Type::Shard, 0.7f, 14.0f, 6.0f);
        engine::RigidBody &body = shard->Add<engine::RigidBody>();
        const float a = static_cast<float>(fxRng() % 360) * DEG;
        body.velocity = {std::cos(a) * 220.0f, std::sin(a) * 220.0f - 160.0f};
        body.gravity = true;
    }
}

void BubbleGame::DropFx(engine::Vec2 center, const char *sprite) {
    engine::GameObject *drop = SpawnFx(center, BUBBLE_DIAMETER, sprite, WHITE, 1);
    if (!drop) return;
    drop->Add<Fx>(Fx::Type::Drop, 2.2f, BUBBLE_DIAMETER, BUBBLE_DIAMETER * 0.85f);
    engine::RigidBody &body = drop->Add<engine::RigidBody>();
    body.velocity = {static_cast<float>(static_cast<int>(fxRng() % 220) - 110),
                     -80.0f - static_cast<float>(fxRng() % 140)};
    body.gravity = true;
}

void BubbleGame::UpdateEffects(float dt) {
    // The engine's physics moves the shards and falling bubbles: the effects
    // World has no colliders, so StepPhysics is pure gravity integration.
    engine::PhysicsSettings settings;
    settings.gravity = 2200.0f;
    settings.maxFallSpeed = 1600.0f;
    engine::systems::StepPhysics(fx, dt, settings);
    fx.Each<Fx, engine::Transform, engine::Renderable>(
        [&](engine::GameObject &o, Fx &f, engine::Transform &t, engine::Renderable &r) {
            f.age += dt;
            const float k = f.life > 0.0f ? f.age / f.life : 1.0f;
            if (k >= 1.0f || t.position.y > FX_REMOVE_BELOW) {
                fx.Destroy(o.Id());   // deferred: safe inside Each, freed at Flush
                return;
            }
            const engine::Vec2 c = t.Center();
            const float eased = 1.0f - (1.0f - k) * (1.0f - k);
            const float size = Lerp(f.startSize, f.endSize, eased);
            t.size = {size, size};
            t.position = {c.x - size * 0.5f, c.y - size * 0.5f};
            float fade = 1.0f - k;
            if (f.type == Fx::Type::Drop) fade = k < 0.7f ? 1.0f : (1.0f - k) / 0.3f;
            r.color.a = static_cast<uint8_t>(static_cast<float>(f.alpha) * std::clamp(fade, 0.0f, 1.0f));
        });
}

void BubbleGame::UpdateFeedback(float dt) {
    for (Feedback &f : feedback) {
        if (f.life > 0.0f) f.age += dt;
    }
}

void BubbleGame::Say(const char *text, engine::Vec2 where, SDL_Color color, float life) {
    Feedback &f = feedback[feedbackNext];
    feedbackNext = (feedbackNext + 1) % feedback.size();
    std::snprintf(f.text, sizeof f.text, "%s", text);
    f.position = where;
    f.color = color;
    f.age = 0.0f;
    f.life = life;
}

void BubbleGame::Log(const std::string &line) {
    if (logger) logger(line);
}

// --- drawing data ------------------------------------------------------------------------------

void BubbleGame::SyncTransforms() {
    // Every attached bubble is drawn where the grid and the current descent
    // put it - the same centre the collision step used.
    for (const Cell &c : board.OccupiedCells()) {
        engine::GameObject *o = world.Find(board.IdAt(c));
        if (!o) continue;
        const engine::Vec2 center = board.Grid().Center(c, layout);
        engine::Transform *t = o->Get<engine::Transform>();
        t->position = {center.x - BUBBLE_RADIUS, center.y - BUBBLE_RADIUS};
        const Bubble *b = o->Get<Bubble>();
        engine::Renderable *r = o->Get<engine::Renderable>();
        const char *sprite = SpriteFor(b->kind, b->color, b->armor);
        if (r->sprite != sprite) r->sprite = sprite;
    }
    if (engine::GameObject *o = world.Find(projectileId)) {
        const Projectile *p = o->Get<Projectile>();
        engine::Transform *t = o->Get<engine::Transform>();
        if (p && t) t->position = {p->center.x - BUBBLE_RADIUS, p->center.y - BUBBLE_RADIUS};
    }
    if (engine::GameObject *o = world.Find(ceilingId)) {
        o->Get<engine::Transform>()->size.y = CEILING_THICKNESS + offset;
    }
}

const char *BubbleGame::SpriteFor(BubbleKind kind, int color, int armor) {
    static const char *const colors[COLOR_COUNT] = {"bubble_red", "bubble_green", "bubble_blue", "bubble_yellow"};
    switch (kind) {
    case BubbleKind::Armored: return armor >= ARMOR_HP ? "armor_full" : "armor_cracked";
    case BubbleKind::Bomb: return "bomb";
    case BubbleKind::Normal: break;
    }
    return colors[std::clamp(color, 0, COLOR_COUNT - 1)];
}

const char *BubbleGame::SpriteFor(ShotType shot) {
    return shot.bomb ? "bomb_shot" : SpriteFor(BubbleKind::Normal, shot.color, 0);
}

SDL_Color BubbleGame::ColorOf(int color) {
    static const SDL_Color palette[COLOR_COUNT] = {
        {232, 72, 85, 255},    // red, triangle
        {72, 196, 112, 255},   // green, ring
        {70, 138, 240, 255},   // blue, square
        {246, 200, 64, 255},   // yellow, cross
    };
    return palette[std::clamp(color, 0, COLOR_COUNT - 1)];
}

} // namespace bubble
