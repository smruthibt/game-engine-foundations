// Bubble Shooter: the board's geometry and rules, on small predefined boards.
//   - hex-grid neighbours and row parity
//   - same-colour groups
//   - ceiling connectivity and what drops
//   - choosing the attachment cell; occupied cells are never overwritten
//   - the swept shot: wall reflection, no tunnelling, earliest contact,
//     frame-size independence, and the guide matching the projectile
#include "TestSupport.hpp"

#include "Board.hpp"
#include "ShotPhysics.hpp"

#include <algorithm>
#include <map>

using namespace bubble;
using test::Check;

namespace {

std::set<Cell> AsSet(const std::vector<Cell> &cells) { return std::set<Cell>(cells.begin(), cells.end()); }

std::set<Cell> NeighborSet(const HexGrid &grid, Cell c) {
    Cell out[6];
    const int n = grid.Neighbors(c, out);
    return std::set<Cell>(out, out + n);
}

// A board on its own World, as the game makes it.
struct Fixture {
    engine::World world;
    Board board;
    explicit Fixture(const std::vector<std::string> &rows, HexGrid grid = HexGrid()) : board(world, grid) {
        world.ReserveObjects(256, false);
        board.Load(rows);
    }
};

// A reference: step the circle forward in tiny increments and report where it
// first overlaps a bubble or the ceiling (reflecting at the walls). Slow and
// obviously right, to check the analytic sweep against. It accumulates in
// double: tens of thousands of float steps drift by about a unit on their own.
SweepResult Reference(const Board &board, const Layout &layout, engine::Vec2 start, engine::Vec2 dir, double maxDistance) {
    SweepResult r;
    const double step = 0.05;
    const double minX = layout.left + layout.radius, maxX = layout.right - layout.radius;
    double px = start.x, py = start.y, dx = dir.x, dy = dir.y;
    auto done = [&](SweepResult::Stop stop, Cell c = Cell{}) {
        r.stop = stop;
        r.cell = c;
        r.position = {static_cast<float>(px), static_cast<float>(py)};
        return r;
    };
    for (double traveled = 0.0; traveled < maxDistance; traveled += step) {
        for (const Cell &c : board.OccupiedCells()) {
            const engine::Vec2 center = board.Grid().Center(c, layout);
            if (std::hypot(px - center.x, py - center.y) <= CONTACT_DISTANCE) return done(SweepResult::Stop::Bubble, c);
        }
        if (py <= layout.ceilingY + layout.radius) return done(SweepResult::Stop::Ceiling);
        px += dx * step;
        py += dy * step;
        if (px < minX) { px = 2 * minX - px; dx = -dx; ++r.bounces; }
        if (px > maxX) { px = 2 * maxX - px; dx = -dx; ++r.bounces; }
    }
    return done(SweepResult::Stop::Distance);
}

} // namespace

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Bubble Shooter: board geometry and rules\n");
    ReserveComponentPools();
    const HexGrid grid;
    const Layout layout;

    test::Section("Hex grid: neighbours and row parity");
    {
        Check(grid.CellCount() == static_cast<int>(MAX_CELLS), "the grid has 207 cells (9 rows of 12, 9 of 11)", grid.CellCount());
        bool roundTrip = true;
        for (int i = 0; i < grid.CellCount(); ++i) roundTrip = roundTrip && grid.Index(grid.CellAt(i)) == i;
        Check(roundTrip, "every cell's index and the cell at that index agree");
        Check(grid.ColsInRow(0) == 12 && grid.ColsInRow(1) == 11 && !grid.InBounds({1, 11}) && grid.InBounds({0, 11}),
              "even rows hold 12 cells, odd rows (shifted right) 11");

        Check(NeighborSet(grid, {2, 5}) == std::set<Cell>{{2, 4}, {2, 6}, {1, 4}, {1, 5}, {3, 4}, {3, 5}},
              "even row (2,5): same row +-1, and columns 4,5 of the odd rows above and below");
        Check(NeighborSet(grid, {3, 5}) == std::set<Cell>{{3, 4}, {3, 6}, {2, 5}, {2, 6}, {4, 5}, {4, 6}},
              "odd row (3,5): same row +-1, and columns 5,6 of the even rows above and below");
        Check(NeighborSet(grid, {0, 0}) == std::set<Cell>{{0, 1}, {1, 0}}, "corner (0,0) has two neighbours: no row -1, no column -1");
        Check(NeighborSet(grid, {0, 11}) == std::set<Cell>{{0, 10}, {1, 10}}, "even row's last cell (0,11): (1,11) does not exist");
        Check(NeighborSet(grid, {1, 10}) == std::set<Cell>{{1, 9}, {0, 10}, {0, 11}, {2, 10}, {2, 11}},
              "odd row's last cell (1,10) touches both ends of the even rows");

        bool symmetric = true, unitDistance = true, othersFarther = true;
        for (int i = 0; i < grid.CellCount(); ++i) {
            const Cell a = grid.CellAt(i);
            const std::set<Cell> around = NeighborSet(grid, a);
            for (const Cell &b : around) {
                symmetric = symmetric && NeighborSet(grid, b).count(a) == 1;
                unitDistance = unitDistance && test::Near(Distance(grid.Center(a, layout), grid.Center(b, layout)), BUBBLE_DIAMETER, 1e-3);
            }
            for (int j = 0; j < grid.CellCount(); ++j) {
                const Cell b = grid.CellAt(j);
                if (i == j || around.count(b)) continue;
                othersFarther = othersFarther && Distance(grid.Center(a, layout), grid.Center(b, layout)) > BUBBLE_DIAMETER * 1.5f;
            }
        }
        Check(symmetric, "neighbourhood is symmetric for every cell of both parities");
        Check(unitDistance, "every pair of neighbours is exactly one diameter apart (true hex packing)");
        Check(othersFarther, "every non-neighbour is more than 1.5 diameters away");

        Layout lowered = layout;
        lowered.ceilingY += 3.0f * ROW_HEIGHT;
        bool nearest = true;
        for (int i = 0; i < grid.CellCount(); ++i) {
            const Cell c = grid.CellAt(i);
            nearest = nearest && grid.Nearest(grid.Center(c, layout), layout) == c &&
                      grid.Nearest(grid.Center(c, lowered), lowered) == c;
        }
        Check(nearest, "Nearest() maps each cell centre back to its cell, before and after a descent");
        Check(test::Near(grid.Center({0, 0}, layout).x, BOARD_LEFT + BUBBLE_RADIUS, 1e-4) &&
                  test::Near(grid.Center({1, 10}, layout).x, BOARD_RIGHT - BUBBLE_RADIUS * 2.0f, 1e-3) &&
                  test::Near(grid.Center({0, 11}, layout).x, BOARD_RIGHT - BUBBLE_RADIUS, 1e-3),
              "no cell crosses a wall: row edges sit exactly at the walls");
    }

    test::Section("Same-colour groups");
    {
        Fixture f({"RRGGB*......", "R#GY......."});
        Check(AsSet(SameColorGroup(f.board, {0, 0})) == std::set<Cell>{{0, 0}, {0, 1}, {1, 0}},
              "three connected reds form a group (across the row parity)");
        Check(AsSet(SameColorGroup(f.board, {0, 2})) == std::set<Cell>{{0, 2}, {0, 3}, {1, 2}}, "greens form their own group");
        Check(SameColorGroup(f.board, {1, 1}).empty(), "an armored bubble is never in a group");
        Check(SameColorGroup(f.board, {0, 5}).empty(), "a bomb is never in a group");
        Check(SameColorGroup(f.board, {0, 4}).size() == 1, "a lone blue is a group of one");
        Check(SameColorGroup(f.board, {5, 5}).empty(), "an empty cell has no group");
        Fixture g({"RR#RR.......", "..........."});
        Check(SameColorGroup(g.board, {0, 0}).size() == 2, "a group does not reach through an armored bubble");
    }

    test::Section("Ceiling connectivity and drops");
    {
        Fixture f({"RR..........", "R..........", ".G..........", "......B....."});
        Check(AsSet(FloatingCells(f.board)) == std::set<Cell>{{3, 6}}, "a bubble with no path to row 0 floats");
        const size_t before = f.world.Objects().Stats().inUse;
        const engine::ObjectId removed = f.board.IdAt({1, 0});
        f.board.Remove({1, 0});
        Check(removed != engine::NO_OBJECT && f.world.Find(removed) == nullptr && !f.board.Occupied({1, 0}) && f.board.Count() == 4,
              "a removed bubble leaves the index at once (and World::Find no longer sees it)");
        Check(f.world.Objects().Stats().inUse == before, "...but its pool slot is held until the World's Flush (deferred destroy)");
        f.world.Flush();
        Check(f.world.Objects().Stats().inUse == before - 1, "Flush returns the slot");
        Check(AsSet(FloatingCells(f.board)) == std::set<Cell>{{2, 1}, {3, 6}}, "cutting the link leaves the lower bubble hanging: it drops");
        Fixture empty({});
        Check(FloatingCells(empty.board).empty(), "an empty board has nothing to drop");
        Fixture chain({"R...........", "G..........", "B...........", "Y.........."});
        Check(FloatingCells(chain.board).empty(), "a long chain hanging from the ceiling stays");
    }

    test::Section("Attachment: a legal empty cell, never an occupied one");
    {
        Fixture f({"RRRRRRRRRRRR"});
        const engine::Vec2 below = grid.Center({1, 4}, layout);
        Check(ChooseAttachCell(f.board, layout, {below.x + 3, below.y + 2}, Cell{0, 5}) == Cell{1, 4},
              "touching (0,5) from below-left: the empty neighbour nearest the shot");
        const engine::Vec2 a = grid.Center({1, 4}, layout), b = grid.Center({1, 5}, layout);
        Check(ChooseAttachCell(f.board, layout, {(a.x + b.x) * 0.5f, a.y}, Cell{0, 5}) == Cell{1, 4},
              "exactly between two empty cells: the tie goes to the lower column (deterministic)");

        Fixture crowd({"RRRRRRRRRRRR", "RRRRRRRRRRR", "RRRRR.RRRRRR"});
        const engine::Vec2 hole = grid.Center({2, 5}, layout);
        const std::optional<Cell> c = ChooseAttachCell(crowd.board, layout, {hole.x, hole.y + 5}, Cell{1, 5});
        Check(c && *c == Cell{2, 5}, "into a one-cell gap the projectile reached");
        bool neverOccupied = true;
        for (int i = 0; i < grid.CellCount(); ++i) {
            const engine::Vec2 p = grid.Center(grid.CellAt(i), layout);
            for (const Cell &hit : crowd.board.OccupiedCells()) {
                const std::optional<Cell> choice = ChooseAttachCell(crowd.board, layout, p, hit);
                if (choice && (crowd.board.Occupied(*choice) || !grid.InBounds(*choice))) neverOccupied = false;
            }
        }
        Check(neverOccupied, "from every contact point and every touched bubble: never an occupied or out-of-bounds cell");

        Fixture top({"............"});
        const engine::Vec2 ceilingPoint{grid.Center({0, 7}, layout).x + 10.0f, layout.ceilingY + BUBBLE_RADIUS};
        Check(ChooseAttachCell(top.board, layout, ceilingPoint, std::nullopt) == Cell{0, 7}, "at the ceiling: the row-0 cell under the shot");
        Check(ChooseAttachCell(top.board, layout, {BOARD_LEFT + BUBBLE_RADIUS, ceilingPoint.y}, std::nullopt) == Cell{0, 0},
              "at the ceiling against the left wall: (0,0)");
        Check(ChooseAttachCell(top.board, layout, {BOARD_RIGHT - BUBBLE_RADIUS, ceilingPoint.y}, std::nullopt) == Cell{0, 11},
              "at the ceiling against the right wall: (0,11)");

        Fixture edge({"............", "..........R"});
        const engine::Vec2 side = grid.Center({1, 10}, layout);
        const std::optional<Cell> e = ChooseAttachCell(edge.board, layout, {side.x + 20, side.y + 30}, Cell{1, 10});
        Check(e && grid.InBounds(*e) && !edge.board.Occupied(*e), "beside the right wall: an in-bounds cell, never (1,11)");

        Fixture tiny({"RRRR", "RRR"}, HexGrid(2, 4));
        Check(!ChooseAttachCell(tiny.board, layout, grid.Center({1, 1}, layout), Cell{1, 1}).has_value(),
              "a completely full grid: no legal cell (the game fizzles the shot)");
        Check(tiny.board.Count() == 7, "...and the board is untouched");
        Check(!tiny.board.Place({0, 0}, 12345) && tiny.board.IdAt({0, 0}) != 12345, "Place() refuses an occupied cell");
        Check(!tiny.board.Place({0, 9}, 12345) && !tiny.board.Place({-1, 0}, 12345), "Place() refuses cells outside the board");
    }

    test::Section("Bomb chains");
    {
        Fixture f({"RR***R......", ".G........."});
        const BlastResult one = ChainBlast(f.board, {Cell{0, 2}});
        Check(one.bombsExploded == 3, "a bomb whose blast reaches other bombs sets them off: 3 explode", one.bombsExploded);
        Check(one.removed == std::set<Cell>{{0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 1}},
              "every bubble next to an exploding bomb is removed, the bombs too");
        Check(!one.removed.count({0, 0}), "a bubble two cells from every bomb survives");
        const BlastResult none = ChainBlast(f.board, {Cell{0, 0}});
        Check(none.removed.empty() && none.bombsExploded == 0, "a fuse on something that is not a bomb does nothing");
        const BlastResult center = ChainBlast(f.board, {}, {Cell{1, 0}});
        Check(center.removed == std::set<Cell>{{0, 0}, {0, 1}, {1, 1}} && center.bombsExploded == 0,
              "a blast centre (where a bomb shot lands) clears its six neighbours only");
    }

    test::Section("The swept shot: walls, contact, tunnelling");
    {
        Fixture empty({});
        const engine::Vec2 start{LAUNCHER_X, LAUNCHER_Y};
        SweepLimits far;
        far.distance = 5000.0f;
        const SweepResult up = Sweep(empty.board, layout, start, AimDirection(0.0f), far);
        Check(up.stop == SweepResult::Stop::Ceiling && test::Near(up.position.x, LAUNCHER_X, 1e-3) &&
                  test::Near(up.position.y, BOARD_TOP + BUBBLE_RADIUS, 1e-3),
              "straight up on an empty board: stops at the ceiling, x unchanged");

        std::vector<engine::Vec2> path;
        const SweepResult left = Sweep(empty.board, layout, start, AimDirection(-60.0f * test::DEG), far, &path);
        Check(left.bounces >= 1 && path.size() >= 3 && test::Near(path[1].x, BOARD_LEFT + BUBBLE_RADIUS, 1e-3),
              "aimed left at 60 degrees: reflects exactly at the left wall line");
        const engine::Vec2 inDir = AimDirection(-60.0f * test::DEG);
        const engine::Vec2 out{path[2].x - path[1].x, path[2].y - path[1].y};
        Check(out.x > 0 && test::Near(std::atan2(out.x, -out.y), -std::atan2(inDir.x, -inDir.y), 1e-3),
              "angle of reflection equals angle of incidence");
        const SweepResult right = Sweep(empty.board, layout, start, AimDirection(60.0f * test::DEG), far);
        Check(test::Near(right.position.x, 2 * LAUNCHER_X - left.position.x, 1e-2) && test::Near(right.position.y, left.position.y, 1e-2),
              "aiming +60 is the mirror image of aiming -60");

        Fixture one({"", "", "", "", "", ".....R....."});
        const engine::Vec2 target = grid.Center({5, 5}, layout);
        const engine::Vec2 aim{target.x - start.x, target.y - start.y};
        const float len = std::sqrt(aim.x * aim.x + aim.y * aim.y);
        SweepLimits huge;
        huge.distance = 100000.0f;   // a whole flight in one step: far faster than any frame
        const SweepResult hit = Sweep(one.board, layout, start, {aim.x / len, aim.y / len}, huge);
        Check(hit.stop == SweepResult::Stop::Bubble && hit.cell == Cell{5, 5}, "a huge single step cannot pass through a bubble");
        Check(test::Near(Distance(hit.position, target), CONTACT_DISTANCE, 1e-2), "it stops exactly at contact distance");

        Fixture two({"", "", "", ".....R.....", "", ".....R....."});
        const SweepResult first = Sweep(two.board, layout, start, AimDirection(0.0f), huge);
        Check(first.stop == SweepResult::Stop::Bubble && first.cell == Cell{5, 5}, "two bubbles in line: the earlier contact wins");

        Fixture gap({"", "", "", "....R.R...."});
        const SweepResult through = Sweep(gap.board, layout, start, AimDirection(0.0f), huge);
        Check(through.stop == SweepResult::Stop::Ceiling, "a shot passes through a gap one bubble wide");

        SweepLimits guide;
        guide.distance = 100000.0f;
        guide.maxBounces = 1;
        const SweepResult limited = Sweep(empty.board, layout, start, AimDirection(-75.0f * test::DEG), guide);
        Check(limited.stop == SweepResult::Stop::BounceLimit && limited.bounces == 1,
              "a guide limited to one reflection stops at the second wall");

        // At -45 degrees the shot meets the left wall at y = 623 and, reflected,
        // crosses row 5 near x = 822: the bubble at (5,3) (x = 832).
        Fixture wallThenBubble({"", "", "", "", "", "...R......."});
        const SweepResult wb = Sweep(wallThenBubble.board, layout, start, AimDirection(-45.0f * test::DEG), huge);
        Check(wb.stop == SweepResult::Stop::Bubble && wb.cell == Cell{5, 3} && wb.bounces == 1,
              "after reflecting off a wall the shot touches the bubble on its new path");
    }

    test::Section("The sweep against a brute-force reference, and frame-size independence");
    {
        Fixture f({"RGBYRGBYRGBY", "GBYRGBYRGBY", "BY.GBY.GBYRG", "Y.GBY..BYR.", "R....GB....R", "...B...R..."});
        int agree = 0, total = 0;
        for (int deg = -76; deg <= 76; deg += 4) {
            const engine::Vec2 d = AimDirection(static_cast<float>(deg) * test::DEG);
            SweepLimits limits;
            limits.distance = 4000.0f;
            const SweepResult exact = Sweep(f.board, layout, {LAUNCHER_X, LAUNCHER_Y}, d, limits);
            const SweepResult slow = Reference(f.board, layout, {LAUNCHER_X, LAUNCHER_Y}, d, 4000.0f);
            ++total;
            if (exact.stop == slow.stop && exact.cell == slow.cell && Distance(exact.position, slow.position) < 0.5f) {
                ++agree;
            } else {
                std::printf("        angle %d: sweep stop %d cell (%d,%d) at (%.2f, %.2f) bounces %d; reference stop %d cell (%d,%d) "
                            "at (%.2f, %.2f) bounces %d\n",
                            deg, static_cast<int>(exact.stop), exact.cell.row, exact.cell.col, static_cast<double>(exact.position.x),
                            static_cast<double>(exact.position.y), exact.bounces, static_cast<int>(slow.stop), slow.cell.row,
                            slow.cell.col, static_cast<double>(slow.position.x), static_cast<double>(slow.position.y), slow.bounces);
            }
        }
        Check(agree == total, "at 39 angles the analytic sweep matches a 0.05-unit stepped reference", agree, total);

        bool same = true;
        for (int deg = -76; deg <= 76; deg += 8) {
            const engine::Vec2 d = AimDirection(static_cast<float>(deg) * test::DEG);
            SweepLimits whole;
            whole.distance = 4000.0f;
            const SweepResult once = Sweep(f.board, layout, {LAUNCHER_X, LAUNCHER_Y}, d, whole);
            for (float dt : {1.0f / 30.0f, 1.0f / 144.0f, 0.05f}) {
                engine::Vec2 p{LAUNCHER_X, LAUNCHER_Y}, dir = d;
                SweepResult step;
                for (int frame = 0; frame < 2000; ++frame) {
                    SweepLimits l;
                    l.distance = SHOT_SPEED * dt;
                    step = Sweep(f.board, layout, p, dir, l);
                    p = step.position;
                    dir = step.direction;
                    if (step.stop != SweepResult::Stop::Distance) break;
                }
                same = same && step.stop == once.stop && step.cell == once.cell && Distance(step.position, once.position) < 0.05f;
            }
        }
        Check(same, "a flight swept frame by frame (30, 144, 20 fps) ends where one whole sweep does: the guide is the shot");
    }

    return test::Finish();
}
