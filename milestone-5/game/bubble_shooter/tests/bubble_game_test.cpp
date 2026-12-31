// Bubble Shooter: the whole game, headless, driven frame by frame through the
// same input events, chord events and pools as the real window.
//   - the starting level; firing; victory and defeat
//   - armored and bomb bubbles; chains; special-only endgames
//   - score and combo rules
//   - the shot queue: colours that leave the board
//   - pause and restart; stale input after a restart or a focus loss
//   - the LEFT+RIGHT chord: once per chord, rejections consume nothing,
//     precision's effects, and what it must not touch
//   - pool exhaustion, slot reuse over many restarts, and frame-rate independence
#include "TestSupport.hpp"

#include <algorithm>
#include <map>
#include <random>

using namespace bubble;
using test::Check;
using test::Harness;

namespace {

GameConfig Level(std::vector<std::string> rows, float descent = 100.0f) {
    GameConfig c;
    c.layout = std::move(rows);
    c.descentPeriod = descent;
    c.descentPeriodMin = descent;
    return c;
}

int CountKind(const Board &board, BubbleKind kind) {
    int n = 0;
    for (const Cell &c : board.OccupiedCells()) n += board.At(c)->kind == kind;
    return n;
}

int MaxRow(const Board &board) {
    int row = -1;
    for (const Cell &c : board.OccupiedCells()) row = std::max(row, c.row);
    return row;
}

bool QueueValid(const BubbleGame &game) {
    const std::vector<int> colors = game.GetBoard().ColorsPresent();
    auto ok = [&](ShotType s) {
        return s.bomb ? colors.empty() : std::find(colors.begin(), colors.end(), s.color) != colors.end();
    };
    return game.GetBoard().Count() == 0 || (ok(game.Current()) && ok(game.Next()));
}

// Everything the board's index, the World and the pools must agree on.
bool Consistent(const BubbleGame &game, std::string *why) {
    const Board &board = game.GetBoard();
    const engine::World &world = game.BoardWorld();
    size_t bubbles = 0;
    std::vector<engine::Vec2> centers;
    for (const Cell &c : board.OccupiedCells()) {
        const engine::GameObject *o = world.Find(board.IdAt(c));
        if (!o || !o->Get<Bubble>() || !(o->Get<Bubble>()->cell == c) || !board.Grid().InBounds(c)) {
            *why = "a cell's object is missing or disagrees about its cell";
            return false;
        }
        centers.push_back(o->Get<engine::Transform>()->Center());
        ++bubbles;
    }
    for (size_t i = 0; i < centers.size(); ++i) {
        if (centers[i].x < BOARD_LEFT + BUBBLE_RADIUS - 0.01f || centers[i].x > BOARD_RIGHT - BUBBLE_RADIUS + 0.01f) {
            *why = "a bubble crosses a wall";
            return false;
        }
        for (size_t j = i + 1; j < centers.size(); ++j) {
            if (Distance(centers[i], centers[j]) < BUBBLE_DIAMETER - 0.01f) {
                *why = "two attached bubbles overlap";
                return false;
            }
        }
    }
    const size_t expected = STATIC_BOARD_OBJECTS + bubbles + (game.ShotInFlight() ? 1 : 0);
    if (world.Objects().Stats().inUse != expected || world.Count() != expected) {
        *why = "the board pool's use does not match the board";
        return false;
    }
    return true;
}

} // namespace

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Bubble Shooter: the game, headless\n");

    test::Section("The level at start (rubric: colours, layers)");
    size_t startInUse = 0;
    {
        Harness h;
        const BubbleGame &g = h.game;
        const Board &b = g.GetBoard();
        Check(b.Count() == 69 && MaxRow(b) == 5, "six staggered rows: 69 bubbles in rows 0-5", b.Count(), MaxRow(b));
        Check(b.ColorsPresent().size() == 4, "all four ordinary colours are on the board");
        Check(CountKind(b, BubbleKind::Armored) == 5 && CountKind(b, BubbleKind::Bomb) == 4, "five armored bubbles and four bombs");
        Check(FloatingCells(b).empty(), "everything hangs from the ceiling");
        Check(QueueValid(g) && !g.Current().bomb && !g.Next().bomb, "current and next are colours on the board");
        Check(g.GetPhase() == Phase::Playing && g.Score() == 0 && g.Combo() == 0 && !g.Paused(), "playing, score 0, combo 0");
        Check(test::Near(g.DescentRemaining(), DESCENT_PERIOD, 1e-6), "the descent countdown starts full");
        startInUse = g.BoardWorld().Objects().Stats().inUse;
        Check(startInUse == STATIC_BOARD_OBJECTS + 69, "the board pool holds the static pieces and every bubble", static_cast<double>(startInUse));
        Check(g.BoardWorld().Objects().Pooled() && !g.BoardWorld().Objects().Overflows() &&
                  g.BoardWorld().Objects().Stats().capacity == BOARD_OBJECT_CAPACITY,
              "the board's GameObjects come from a reserved pool that never overflows to the heap");
        Check(g.FxWorld().Objects().Pooled() && !g.FxWorld().Objects().Overflows(), "so do the effects'");
        Check(test::ComponentHeapLive() == 0 && g.BoardWorld().Objects().HeapLive() == 0, "no component or object came from new");
        std::string why;
        Check(Consistent(g, &why), "board index, World and pool agree" + (why.empty() ? "" : ": " + why));
    }

    test::Section("Firing, matching and victory");
    {
        Harness h(Level({".....RR....."}));
        Check(h.game.Current() == ShotType::Color(0) && h.game.Next() == ShotType::Color(0),
              "the only colour left is the only colour loaded");
        Check(h.game.Fire() && h.game.ShotInFlight(), "SPACE's action fires a shot");
        Check(!h.game.Fire(), "no second shot while one is in flight");
        h.Run(1.0f);
        Check(!h.game.ShotInFlight() && h.game.LastShot().popped == 3 && h.game.LastShot().attached == Cell{1, 5},
              "straight up between the two reds: attached at (1,5), three popped");
        Check(h.game.GetPhase() == Phase::Won && h.game.Score() == 30 + CLEAR_BONUS, "board cleared: victory, 30 + 500", h.game.Score());
        const float descent = h.game.DescentRemaining();
        h.Down(SDL_SCANCODE_SPACE);
        h.Run(1.0f);
        h.Up(SDL_SCANCODE_SPACE);
        Check(!h.game.ShotInFlight() && h.game.ShotsFired() == 1, "after victory SPACE does nothing");
        Check(!h.game.TogglePause() && h.game.DescentRemaining() == descent, "and the board no longer descends or pauses");
    }

    test::Section("The rules card before play");
    {
        GameConfig withCard;
        withCard.showIntro = true;
        Harness h(withCard);
        Check(h.game.GetPhase() == Phase::Intro, "the game opens on the rules card");
        const float descent = h.game.DescentRemaining();
        h.Down(SDL_SCANCODE_LEFT);
        h.Run(2.0f);
        h.Up(SDL_SCANCODE_LEFT);
        h.Step();
        Check(h.game.DescentRemaining() == descent && h.game.Aim() == 0.0f, "nothing runs while it shows: no descent, no aiming");
        h.Down(SDL_SCANCODE_LEFT);
        h.Down(SDL_SCANCODE_RIGHT);
        h.Step();
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Step();
        h.Tap(SDL_SCANCODE_P);
        h.Tap(SDL_SCANCODE_R);
        Check(h.game.GetPhase() == Phase::Intro && h.game.Precision() == PrecisionState::Ready && !h.game.Paused() &&
                  h.game.Restarts() == 0,
              "the chord, P and R do nothing on the card");
        Check(!h.game.Fire(), "and nothing can be fired");
        h.Tap(SDL_SCANCODE_SPACE);
        Check(h.game.GetPhase() == Phase::Playing && h.game.ShotsFired() == 0 && !h.game.ShotInFlight(),
              "SPACE starts the game, and that press does not fire");
        h.Run(1.0f);
        Check(h.game.DescentRemaining() < descent, "then the countdown runs");
        h.Tap(SDL_SCANCODE_SPACE);
        Check(h.game.ShotsFired() == 1, "and the next SPACE fires");
        h.Run(1.0f);
        h.Tap(SDL_SCANCODE_R);
        Check(h.game.GetPhase() == Phase::Playing && h.game.Restarts() == 1, "R restarts straight into play, not back to the card");

        Harness q(withCard);
        q.Tap(SDL_SCANCODE_ESCAPE);
        Check(q.game.QuitRequested(), "ESC quits from the card");
    }

    test::Section("Scoring and combo");
    {
        ShotReport r;
        int combo = 0;
        r.popped = 3;
        ScoreShot(r, combo);
        Check(r.points == 30 && r.multiplier == 1 && combo == 1, "a pop of 3: 30 x1, combo 1");
        r = ShotReport{};
        r.popped = 3;
        r.dropped = 2;
        ScoreShot(r, combo);
        Check(r.basePoints == 70 && r.points == 140 && combo == 2, "the next successful shot: 3 pops + 2 drops = 70, x2 = 140");
        r = ShotReport{};
        r.cracked = 1;
        ScoreShot(r, combo);
        Check(r.points == 0 && combo == 0, "a shot that removes nothing (even one that cracks armor) resets the combo");
        r = ShotReport{};
        r.blasted = 11;
        ScoreShot(r, combo);
        Check(r.points == 165 && combo == 1, "11 blasted: 165");
        combo = 7;
        r = ShotReport{};
        r.shattered = 1;
        ScoreShot(r, combo);
        Check(r.multiplier == COMBO_MULTIPLIER_CAP && r.points == 40 * COMBO_MULTIPLIER_CAP && combo == 8, "the multiplier caps at x5");

        Harness h(Level({"RR....RR..RR"}));
        h.FireAt(test::AngleTo(h.game, {0, 2}));
        const int s1 = h.game.Score();
        h.FireAt(test::AngleTo(h.game, {0, 3}));
        const int c2 = h.game.Combo(), s2 = h.game.Score();
        h.FireAt(test::AngleTo(h.game, {0, 5}));
        const int s3 = h.game.Score();
        h.FireAt(test::AngleTo(h.game, {0, 9}));
        Check(s1 == 30 && c2 == 0 && s2 == 30, "in play: a pop (x1), then a lone bubble resets the combo");
        Check(s3 == 60 && h.game.Combo() == 2 && h.game.Score() == 120 && h.game.BestCombo() == 2,
              "then pop (x1 again), pop (x2): 30 + 0 + 30 + 60 = 120", h.game.Score());

        Harness d(Level({"RR..........", "#.........."}));
        d.FireAt(test::AngleTo(d.game, {0, 2}));
        const ShotReport &s = d.game.LastShot();
        Check(s.popped == 3 && s.dropped == 1 && s.cracked == 1 && s.points == 50,
              "popping the reds drops the armored bubble they held: 30 + 20 (it was cracked first)", s.points);
        Check(d.game.GetPhase() == Phase::Won && d.game.Score() == 550, "and the board is clear: 550", d.game.Score());
    }

    test::Section("Armored bubbles");
    {
        Harness h(Level({"RR#....RRR.."}));
        h.FireAt(test::AngleTo(h.game, {1, 0}));
        const Bubble *armor = h.game.GetBoard().At({0, 2});
        Check(h.game.LastShot().popped == 3 && h.game.LastShot().cracked == 1 && armor && armor->armor == 1,
              "a match next to an armored bubble takes one armor, once, though two popped bubbles touch it");
        Check(std::string(BubbleGame::SpriteFor(armor->kind, armor->color, armor->armor)) == "armor_cracked",
              "and it is drawn cracked");
        h.FireAt(test::AngleTo(h.game, {0, 2}));
        const ShotReport &s = h.game.LastShot();
        Check(s.directArmor && s.shattered == 1 && !h.game.GetBoard().Occupied({0, 2}), "a direct hit takes the last armor: it breaks");
        Check(s.dropped == 1 && s.points == (POINTS_SHATTER + POINTS_DROP) * 2, "the shot that stuck under it drops: (40 + 20) x2", s.points);
        Check(SameColorGroup(h.game.GetBoard(), {0, 7}).size() == 3, "armored bubbles never joined the red group");
        const size_t fxLive = h.game.FxWorld().Count();
        h.Run(2.0f);
        Check(fxLive > 0 && h.game.GetPhase() == Phase::Playing, "the falling bubble is an effect: it passes the danger line and nobody loses");
    }

    test::Section("Bombs and chains");
    {
        Harness h(Level({"RRGGBBYYRRGG", "GGBB#YY#RRB", "BBYY#**#GGRR", "YYRR#*#BBGG", "RRGG....BBYY"}));
        const int before = h.game.GetBoard().Count();
        h.FireAt(0.0f);
        const ShotReport &s = h.game.LastShot();
        Check(s.directBomb && s.bombs == 3, "a direct hit sets off the bomb, and its blast sets off two more", s.bombs);
        Check(s.blasted == 11 && s.popped == 0 && s.shattered == 0, "eleven bubbles blasted, the shot itself among them", s.blasted);
        Check(CountKind(h.game.GetBoard(), BubbleKind::Armored) == 1, "armored bubbles in a blast are destroyed whatever their armor");
        Check(h.game.GetBoard().Count() == before + 1 - 11 && s.points == 165, "removed once each: 11 x 15 = 165", s.points);

        Harness m(Level({"RR*#........"}));
        m.FireAt(test::AngleTo(m.game, {1, 0}));
        const ShotReport &t = m.game.LastShot();
        Check(t.popped == 3 && t.bombs == 1 && t.blasted == 2, "a match next to a bomb sets it off; its blast takes the armor beside it");
        Check(t.shattered == 0 && t.cracked == 0, "a blasted armored bubble is not also damaged");
        Check(m.game.GetPhase() == Phase::Won && m.game.Score() == 60 + CLEAR_BONUS, "board clear: 30 + 30 + 500", m.game.Score());
    }

    test::Section("The shot queue and special-only endgames");
    {
        Harness h(Level({"RR#........."}));
        Check(h.game.Next() == ShotType::Color(0), "red queued");
        h.FireAt(test::AngleTo(h.game, {1, 0}));
        Check(h.game.GetBoard().HasOnlySpecials() && h.game.Current().bomb && h.game.Next().bomb,
              "the reds are gone: the queued reds are replaced by bomb shots");
        h.FireAt(test::AngleTo(h.game, {0, 2}));
        Check(h.game.GetPhase() == Phase::Won, "a bomb shot clears the last armored bubble: no board is left unwinnable");

        Harness e(Level({"....####....", "....#*#...."}));
        Check(e.game.Current().bomb && e.game.Next().bomb, "a board of only armored and bomb bubbles loads bomb shots");
        e.FireAt(0.0f);
        Check(e.game.LastShot().bombShot && e.game.LastShot().bombs == 1 && e.game.LastShot().blasted == 5 &&
                  e.game.GetBoard().Count() == 2,
              "it blasts where it lands and chains into the bomb it touched; it never attaches", e.game.LastShot().blasted);
        e.FireAt(test::AngleTo(e.game, {0, 4}));
        e.FireAt(test::AngleTo(e.game, {0, 7}));
        Check(e.game.GetPhase() == Phase::Won && e.game.Score() == 75 + 30 + 45 + CLEAR_BONUS,
              "two more bomb shots clear it: 75 + 15x2 + 15x3 + 500", e.game.Score());
    }

    test::Section("Defeat");
    {
        std::vector<std::string> deep;
        const char *cycle[] = {"RGBYRGBYRGBY", "GBYRGBYRGBY", "BYRGBYRGBYRG", "YRGBYRGBYRG"};
        for (int r = 0; r < 13; ++r) deep.push_back(cycle[r % 4]);
        Harness h(Level(deep, 3.0f));
        h.Run(2.9f);
        Check(h.game.GetPhase() == Phase::Playing && h.game.RowsToDanger() > 0.0f, "thirteen rows: just above the danger line");
        h.Run(0.6f);
        Check(h.game.Descents() == 1 && h.game.GetPhase() == Phase::Lost, "one descent later the bottom row touches it: defeat");
        Check(!h.game.Fire() && !h.game.ShotInFlight(), "no firing after defeat");

        Harness a(Level(deep));
        a.FireAt(0.0f);
        Check(a.game.LastShot().attached.row == 13 && a.game.GetPhase() == Phase::Lost,
              "attaching a bubble across the line (row 13) is a defeat too");
    }

    test::Section("Descent: the board lowers periodically");
    {
        Harness h;
        const engine::ObjectId id = h.game.GetBoard().IdAt({0, 0});
        const float y0 = h.game.BoardWorld().Find(id)->Get<engine::Transform>()->position.y;
        h.Run(DESCENT_PERIOD - 0.1f);
        Check(h.game.Descents() == 0, "nothing before the countdown ends");
        h.Run(0.6f);
        const float y1 = h.game.BoardWorld().Find(id)->Get<engine::Transform>()->position.y;
        Check(h.game.Descents() == 1 && test::Near(y1 - y0, ROW_HEIGHT, 1e-3) &&
                  test::Near(h.game.GetLayout().ceilingY, BOARD_TOP + ROW_HEIGHT, 1e-3),
              "then every bubble and the ceiling move down one row", y1 - y0);
        Check(test::Near(h.game.DescentPeriodNow(), DESCENT_PERIOD - DESCENT_PERIOD_STEP, 1e-4), "and the next period is shorter");
        Check(test::Near(Distance(h.game.GetBoard().Grid().Center({0, 0}, h.game.GetLayout()),
                                  h.game.BoardWorld().Find(id)->Get<engine::Transform>()->Center()),
                         0.0, 1e-3),
              "drawing, collision and the grid share the one offset");
    }

    test::Section("Pause");
    {
        Harness h;
        h.game.SetAim(-20.0f * test::DEG);
        h.game.Fire();
        h.Run(0.1f);
        const engine::Vec2 p = h.game.BoardWorld().Find(h.game.ProjectileId())->Get<Projectile>()->center;
        h.Tap(SDL_SCANCODE_P);
        Check(h.game.Paused() && h.clock.IsPaused(), "P (a press event) pauses: the game timeline itself is paused");
        const float descent = h.game.DescentRemaining(), aim = h.game.Aim();
        h.Down(SDL_SCANCODE_LEFT);
        h.Run(5.0f);
        h.Up(SDL_SCANCODE_LEFT);
        h.Step();
        const engine::Vec2 q = h.game.BoardWorld().Find(h.game.ProjectileId())->Get<Projectile>()->center;
        Check(h.game.DescentRemaining() == descent && h.game.Aim() == aim && q.x == p.x && q.y == p.y,
              "five paused seconds: no descent, no aiming, the shot hangs in the air");
        Check(!h.game.Fire(), "no firing while paused");
        h.Tap(SDL_SCANCODE_P);
        h.Run(1.0f);
        Check(!h.game.Paused() && h.game.DescentRemaining() < descent && !h.game.ShotInFlight(), "P again resumes everything");
        const int fired = h.game.ShotsFired();
        h.Tap(SDL_SCANCODE_P);
        h.Tap(SDL_SCANCODE_SPACE);
        Check(!h.game.Paused() && h.game.ShotsFired() == fired && !h.game.ShotInFlight(),
              "SPACE on the pause card resumes, and that press does not fire");
    }

    test::Section("The LEFT+RIGHT chord: precision mode through the engine's ChordEvents");
    {
        Harness h;
        h.Down(SDL_SCANCODE_LEFT);
        h.Run(0.05f);   // LEFT alone turns the launcher...
        const float turned = h.game.Aim();
        h.Down(SDL_SCANCODE_RIGHT);
        h.Step();       // ...and RIGHT 50 ms later completes the chord
        Check(turned < 0.0f && h.game.Precision() == PrecisionState::Active && h.game.PrecisionActivations() == 1,
              "LEFT then RIGHT within the window: precision on");
        Check(h.game.Aim() == 0.0f, "the chord takes back the turning its first key did");
        Check(h.game.ChordCancelledPresses() >= 1, "ChordEvents cancelled LEFT's waiting press: the chord replaced it");
        h.Run(2.0f);
        Check(h.game.PrecisionActivations() == 1 && h.game.PrecisionRejections() == 0 && h.game.Aim() == 0.0f,
              "held for two seconds: once per chord, not repeatedly; both held do not turn");
        const float remaining = h.game.PrecisionRemaining();
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Step();
        h.Down(SDL_SCANCODE_LEFT);
        h.Down(SDL_SCANCODE_RIGHT);
        h.Step();
        Check(h.game.PrecisionRejections() == 1 && h.game.PrecisionActivations() == 1 && h.game.PrecisionRemaining() < remaining,
              "a second chord while active is rejected: the duration is not restarted");
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Run(PRECISION_DURATION);
        Check(h.game.Precision() == PrecisionState::Cooldown, "after its duration it recharges");
        const float cooldown = h.game.PrecisionCooldown();
        h.Down(SDL_SCANCODE_LEFT);
        h.Down(SDL_SCANCODE_RIGHT);
        h.Step();
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Step();
        Check(h.game.PrecisionRejections() == 2 && h.game.Precision() == PrecisionState::Cooldown && h.game.PrecisionCooldown() < cooldown,
              "a chord while recharging is rejected and changes nothing");
        h.Run(PRECISION_COOLDOWN);
        Check(h.game.Precision() == PrecisionState::Ready, "after the cooldown it is ready again");
        h.Down(SDL_SCANCODE_RIGHT);
        h.Down(SDL_SCANCODE_LEFT);
        h.Step();
        Check(h.game.Precision() == PrecisionState::Active && h.game.PrecisionActivations() == 2, "and the next chord (either order) activates");
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Step();

        Harness slow;
        slow.Down(SDL_SCANCODE_LEFT);
        slow.Run(0.4f);
        slow.Down(SDL_SCANCODE_RIGHT);
        slow.Run(0.2f);
        Check(slow.game.PrecisionActivations() == 0 && slow.game.PrecisionRejections() == 0 && slow.game.Aim() < -15.0f * test::DEG,
              "LEFT held, RIGHT 0.4 s later: no chord - holding to aim never triggers it", slow.game.Aim() / test::DEG);
        Check(slow.game.ShotsFired() == 0, "the aim keys' own presses do nothing but aim");

        Harness fx;
        fx.Down(SDL_SCANCODE_LEFT);
        fx.Down(SDL_SCANCODE_RIGHT);
        fx.Step();
        fx.Up(SDL_SCANCODE_LEFT);
        fx.Up(SDL_SCANCODE_RIGHT);
        fx.Step();
        const float d0 = fx.game.DescentRemaining();
        fx.Run(1.0f);
        Check(test::Near(d0 - fx.game.DescentRemaining(), PRECISION_DESCENT_RATE, 0.01), "precision slows the descent countdown to x0.35",
              d0 - fx.game.DescentRemaining());
        fx.game.SetAim(-60.0f * test::DEG);
        const Guide wide = fx.game.ComputeGuide();
        Check(wide.extended && wide.landing.has_value() && wide.sweep.bounces >= 1, "it extends the guide past the reflection, to the landing cell");
        fx.game.Fire();
        fx.Run(0.1f);
        const Projectile *p = fx.game.BoardWorld().Find(fx.game.ProjectileId())->Get<Projectile>();
        Check(test::Near(p->traveled, SHOT_SPEED * 0.1f, 1.0), "the shot still flies at full speed", p->traveled);
        Check(fx.clock.GetScale() == 1.0 && !fx.clock.IsPaused(), "the engine timeline is not slowed");
        fx.Run(1.0f);   // the shot lands; precision is still active

        // Aiming and input run at full rate during precision: the same LEFT
        // hold turns the launcher exactly as far with and without it.
        auto turn = [](Harness &g) {
            g.game.SetAim(0.0f);
            g.Down(SDL_SCANCODE_LEFT);
            g.Run(0.5f);
            g.Up(SDL_SCANCODE_LEFT);
            g.Step();
            return g.game.Aim();
        };
        Harness plain;
        const bool active = fx.game.Precision() == PrecisionState::Active;
        const float withPrecision = turn(fx), without = turn(plain);
        Check(active && withPrecision < 0.0f && test::Near(withPrecision, without, 1e-5),
              "aiming turns at full speed during precision", withPrecision / test::DEG, without / test::DEG);
        fx.game.SetAim(10.0f * test::DEG);
        fx.Down(SDL_SCANCODE_SPACE);
        fx.Step();
        fx.Up(SDL_SCANCODE_SPACE);
        Check(fx.game.Precision() == PrecisionState::Active && fx.game.ShotInFlight(),
              "and SPACE fires in the very frame it goes down: input is not delayed");
        fx.Run(1.0f);

        Harness normal;
        normal.game.SetAim(-60.0f * test::DEG);
        const Guide shortGuide = normal.game.ComputeGuide();
        float length = 0.0f;
        for (size_t i = 1; i < shortGuide.path.size(); ++i) length += Distance(shortGuide.path[i - 1], shortGuide.path[i]);
        Check(!shortGuide.extended && !shortGuide.landing && length <= GUIDE_LENGTH + 0.01f && shortGuide.sweep.bounces <= 1,
              "without precision: a short guide with at most one reflection", length);

        Harness paused;
        paused.Tap(SDL_SCANCODE_P);
        paused.Down(SDL_SCANCODE_LEFT);
        paused.Down(SDL_SCANCODE_RIGHT);
        paused.Step();
        Check(paused.game.Precision() == PrecisionState::Ready && paused.game.PrecisionRejections() == 1, "a chord while paused is rejected");
    }

    test::Section("Restart, and stale input across it");
    {
        Harness h;
        const ShotType first = h.game.Current(), second = h.game.Next();
        h.FireAt(-30.0f);
        h.FireAt(25.0f);
        h.Down(SDL_SCANCODE_LEFT);
        h.Down(SDL_SCANCODE_RIGHT);
        h.Step();
        h.Up(SDL_SCANCODE_LEFT);
        h.Up(SDL_SCANCODE_RIGHT);
        h.Run(3.0f);
        h.game.SetAim(40.0f * test::DEG);
        h.game.Fire();
        h.Step();
        h.Tap(SDL_SCANCODE_P);
        Check(h.game.ShotsFired() == 3 && h.game.Paused() && h.game.Precision() == PrecisionState::Active, "mid-game: shots, precision, paused, a shot in the air");
        h.Tap(SDL_SCANCODE_R);
        const BubbleGame &g = h.game;
        Check(g.Score() == 0 && g.Combo() == 0 && g.ShotsFired() == 0 && g.LastShot().serial == 0, "R resets score, combo and shots");
        Check(!g.Paused() && g.GetPhase() == Phase::Playing && !g.ShotInFlight(), "unpaused, playing, nothing in flight");
        Check(g.Precision() == PrecisionState::Ready && test::Near(g.DescentRemaining(), DESCENT_PERIOD, 0.05) && g.Descents() == 0 &&
                  g.GetLayout().ceilingY == BOARD_TOP,
              "precision ready, the countdown and the board's height reset");
        Check(g.Aim() == 0.0f && g.Current() == first && g.Next() == second && g.GetBoard().Count() == 69,
              "the same level and the same shot sequence: a true retry");
        Check(g.FxWorld().Count() == 0 && g.BoardWorld().Objects().Stats().inUse == startInUse,
              "every old bubble, shot and effect is gone and its slot reused");

        // LEFT held through the restart, RIGHT 25 ms after LEFT: the engine
        // reports a chord, but it began before the restart, so it is refused.
        Harness s;
        s.Down(SDL_SCANCODE_LEFT);
        s.Step();
        s.Down(SDL_SCANCODE_R);
        s.Step();
        s.Up(SDL_SCANCODE_R);
        s.Down(SDL_SCANCODE_RIGHT);
        s.Step();
        Check(s.game.Restarts() == 1 && s.game.Precision() == PrecisionState::Ready && s.game.PrecisionRejections() == 1,
              "a chord straddling a restart is rejected (keys held through it are locked out)");
        s.Up(SDL_SCANCODE_LEFT);
        s.Up(SDL_SCANCODE_RIGHT);
        s.Step();
        Check(!s.game.ChordLockedOut(), "releasing both aim keys lifts the lockout");
        s.Down(SDL_SCANCODE_LEFT);
        s.Down(SDL_SCANCODE_RIGHT);
        s.Step();
        Check(s.game.Precision() == PrecisionState::Active, "and a fresh chord works");

        Harness same;
        same.Down(SDL_SCANCODE_LEFT);
        same.Down(SDL_SCANCODE_RIGHT);
        same.Down(SDL_SCANCODE_R);
        same.Down(SDL_SCANCODE_SPACE);
        same.Step();
        Check(same.game.Restarts() == 1 && same.game.Precision() == PrecisionState::Ready && same.game.ShotsFired() == 0,
              "R in the same frame as the chord and SPACE: the restart wins, nothing else happens");

        Harness focus;
        focus.game.PauseForFocusLoss();
        Check(focus.game.Paused() && focus.game.ChordLockedOut(), "losing focus pauses and locks out chords");
        focus.Step();
        focus.Tap(SDL_SCANCODE_P);
        Check(!focus.game.Paused() && !focus.game.ChordLockedOut(), "with the keys up, P resumes and chords count again");
    }

    test::Section("Memory: exhaustion and reuse");
    {
        // Component pools are process-wide and sized for one game, so each
        // game here gets its own scope (one launcher alive at a time).
        {
            GameConfig tight = Level({".....RR....."});
            tight.boardObjectCapacity = STATIC_BOARD_OBJECTS + 2;   // the level fills the pool exactly
            Harness h(tight);
            const ShotType current = h.game.Current(), next = h.game.Next();
            Check(!h.game.Fire() && h.game.FireRefusals() == 1, "no slot for the projectile: the launcher refuses");
            Check(h.game.Current() == current && h.game.Next() == next && h.game.Score() == 0 && h.game.ShotsFired() == 0 &&
                      !h.game.ShotInFlight(),
                  "...and the queue, score and shot count are unchanged");
            // World::TryCreate asks HasRoom() before allocating, so the pool's own
            // `refused` counter never sees this refusal; the game counts it.
            Check(h.game.BoardWorld().Objects().Stats().inUse == STATIC_BOARD_OBJECTS + 2 && h.game.BoardWorld().Objects().HeapLive() == 0,
                  "the pool stayed full and nothing came from new (no heap fallback)");
        }
        {
            GameConfig tiny = Level({".....RR....."});
            tiny.boardObjectCapacity = STATIC_BOARD_OBJECTS + 1;
            Harness t(tiny);
            Check(!t.game.LevelBuilt() && t.game.GetBoard().Count() == 1 && !t.game.Status().empty(),
                  "a level that does not fit stops cleanly and says so");
            Check(!t.game.Fire(), "...and the full pool refuses the shot too");
        }
        {
            GameConfig fewFx = Level({"RRGGBBYYRRGG", "GGBB#YY#RRB", "BBYY#**#GGRR", "YYRR#*#BBGG", "RRGG....BBYY"});
            fewFx.fxObjectCapacity = 2;
            Harness f(fewFx);
            f.FireAt(0.0f);
            Check(f.game.EffectsSkipped() > 0 && f.game.LastShot().blasted == 11 && f.game.Score() == 165,
                  "a full effects pool skips effects; the shot's outcome is identical", f.game.EffectsSkipped());
        }
        {
            Harness r;
            std::mt19937 rng(7);
            size_t peak = 0;
            bool stable = true, consistent = true, noHeap = true;
            std::string why;
            for (int i = 0; i < 60; ++i) {
                r.game.SetAim(static_cast<float>(static_cast<int>(rng() % 140) - 70) * test::DEG);
                r.game.Fire();
                r.Run(0.05f + static_cast<float>(rng() % 30) / 100.0f);   // often restarted with the shot still in the air
                consistent = consistent && Consistent(r.game, &why);
                noHeap = noHeap && test::ComponentHeapLive() == 0;
                r.Tap(SDL_SCANCODE_R);
                const engine::PoolStats s = r.game.BoardWorld().Objects().Stats();
                stable = stable && s.inUse == startInUse && r.game.FxWorld().Count() == 0;
                peak = std::max(peak, s.peak);
            }
            Check(stable, "60 restarts, many with a shot in flight: the pool returns to the same use every time");
            Check(consistent, "and the board, World and pool agreed throughout" + (why.empty() ? "" : ": " + why));
            Check(peak <= startInUse + MAX_PROJECTILES && r.game.FireRefusals() == 0,
                  "peak use never grew past one level plus one shot (slots are reused, not leaked)", static_cast<double>(peak));
            std::string heapPools;
            for (const engine::PoolReport &p : engine::PoolReports()) {
                if (p.heapLive) heapPools += " " + p.name;
            }
            Check(noHeap && heapPools.empty(), "with one game alive, no component pool fell back to new" + heapPools);
        }
    }

    test::Section("Long play: invariants after every shot");
    {
        Harness h;
        std::mt19937 rng(581);
        int shots = 0, games = 0, wins = 0, losses = 0;
        bool queue = true, consistent = true, once = true;
        std::string why;
        while (shots < 400) {
            if (h.game.GetPhase() != Phase::Playing) {
                wins += h.game.GetPhase() == Phase::Won;
                losses += h.game.GetPhase() == Phase::Lost;
                ++games;
                h.Tap(SDL_SCANCODE_R);
            }
            h.FireAt(static_cast<float>(static_cast<int>(rng() % 150) - 75));
            ++shots;
            once = once && (h.game.GetPhase() == Phase::Lost || h.game.LastShot().serial == h.game.ShotsFired());
            queue = queue && QueueValid(h.game);
            consistent = consistent && Consistent(h.game, &why);
            h.Run(0.05f);
        }
        std::printf("        (%d shots over %d finished games: %d won, %d lost)\n", shots, games, wins, losses);
        Check(once, "every shot fired was resolved exactly once (one report per shot)");
        Check(queue, "after every shot the queue holds only colours on the board (or bomb shots when none are)");
        Check(consistent, "no overlap, no bubble in a wall, no stale index entry, pool use = board" + (why.empty() ? "" : ": " + why));
        Check(h.game.FireRefusals() == 0 && test::ComponentHeapLive() == 0 && h.game.BoardWorld().Objects().HeapLive() == 0,
              "no refusals, no heap fallback");
    }

    test::Section("Frame-rate independence");
    {
        auto play = [](float dt) {
            Harness h;
            for (float angle : {-40.0f, 12.0f, 55.0f, -5.0f, 30.0f, -70.0f}) {
                h.game.SetAim(angle * test::DEG);
                h.game.Fire();
                for (int i = 0; i < 400 && h.game.ShotInFlight(); ++i) h.Step(dt);
            }
            h.Run(2.0f, dt);
            return std::make_pair(h.game.GetBoard().OccupiedCells(), h.game.Score());
        };
        const auto a = play(1.0f / 30.0f), b = play(1.0f / 144.0f), c = play(0.05f);
        Check(a.first == b.first && a.first == c.first && a.second == b.second && a.second == c.second,
              "the same six shots at 30, 144 and 20 fps leave the same board and score", a.second, b.second);
        auto countdown = [](float dt) {
            Harness h;
            h.Run(5.0f, dt);
            return h.game.DescentRemaining();
        };
        Check(test::Near(countdown(1.0f / 30.0f), DESCENT_PERIOD - 5.0f, 1e-3) && test::Near(countdown(1.0f / 144.0f), DESCENT_PERIOD - 5.0f, 1e-3) &&
                  test::Near(countdown(0.05f), DESCENT_PERIOD - 5.0f, 1e-3),
              "five seconds take five seconds off the descent countdown at every frame rate");
    }

    return test::Finish();
}
