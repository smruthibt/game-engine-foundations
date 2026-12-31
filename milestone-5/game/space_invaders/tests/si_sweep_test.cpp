// Swept projectile hits: earliest impact along the path, no tunnelling at any
// step size, barriers in front absorb first, team filtering, liveness.
#include "Sweep.hpp"
#include "TestHarness.hpp"

#include <vector>

using namespace si;
using sitest::Check;
using sitest::Near;

namespace {
const Vec2 SHOT_HALF = {3.0f, 11.0f};
bool Overlap(Vec2 center, Vec2 half, const Rect &r) {
    return center.x + half.x > r.Left() && center.x - half.x < r.Right() && center.y + half.y > r.Top() &&
           center.y - half.y < r.Bottom();
}
} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Swept hit detection verification\n");

    sitest::Section("A swept box against one target");
    {
        float t = -1.0f;
        const Rect cell = {90.0f, 290.0f, 20.0f, 20.0f};
        const bool hit = SweepBox({100.0f, 500.0f}, {100.0f, 100.0f}, SHOT_HALF, cell, t);
        Check(hit && Near(t, (500.0 - 321.0) / 400.0), "a shot moving up meets the cell where its top reaches the cell's bottom", t);
        Check(!SweepBox({200.0f, 500.0f}, {200.0f, 100.0f}, SHOT_HALF, cell, t), "a path beside the target misses");
        Check(!SweepBox({100.0f + 13.0f, 500.0f}, {100.0f + 13.0f, 100.0f}, SHOT_HALF, cell, t),
              "a path exactly grazing the edge does not count (strict, like Transform::Overlaps)");
        Check(SweepBox({100.0f, 300.0f}, {100.0f, 250.0f}, SHOT_HALF, cell, t) && t == 0.0f, "starting inside is a hit at t = 0");
        Check(!SweepBox({100.0f, 500.0f}, {100.0f, 400.0f}, SHOT_HALF, cell, t), "a path that stops short misses");
    }

    sitest::Section("No tunnelling, however far a shot moves in one step");
    {
        float t = -1.0f;
        const Rect cell = {94.0f, 300.0f, 14.0f, 14.0f};
        const Vec2 from = {100.0f, 1000.0f}, to = {100.0f, -1000.0f};
        Check(!Overlap(from, SHOT_HALF, cell) && !Overlap(to, SHOT_HALF, cell),
              "an overlap test at either end of a 2000 px step sees nothing (this is the gap the engine leaves)");
        Check(SweepBox(from, to, SHOT_HALF, cell, t) && t > 0.0f && t < 1.0f, "the sweep finds the 14 px cell in between", t);
    }

    sitest::Section("The earliest target along the path wins");
    {
        const std::vector<Target> targets = {
            {10, TargetKind::Invader, {90.0f, 200.0f, 60.0f, 40.0f}},
            {20, TargetKind::Barrier, {90.0f, 600.0f, 14.0f, 14.0f}},
        };
        const auto hit = EarliestHit({100.0f, 800.0f}, {100.0f, 100.0f}, SHOT_HALF, Team::Player, targets);
        Check(hit && targets[hit->index].id == 20, "a barrier in front of an invader absorbs the shot first");
        const std::vector<Target> reversed = {targets[1], targets[0]};
        const auto again = EarliestHit({100.0f, 800.0f}, {100.0f, 100.0f}, SHOT_HALF, Team::Player, reversed);
        Check(again && reversed[again->index].id == 20, "whatever order the targets are listed in");
        const std::vector<Target> tie = {{5, TargetKind::Invader, {80.0f, 480.0f, 60.0f, 40.0f}},
                                         {9, TargetKind::Barrier, {94.0f, 490.0f, 14.0f, 14.0f}}};
        const auto tied = EarliestHit({100.0f, 500.0f}, {100.0f, 400.0f}, SHOT_HALF, Team::Player, tie);
        Check(tied && tie[tied->index].kind == TargetKind::Barrier, "an exact tie goes to the barrier (it is in front)");
    }

    sitest::Section("Team filtering");
    {
        const std::vector<Target> targets = {
            {1, TargetKind::Invader, {90.0f, 300.0f, 60.0f, 40.0f}},
            {2, TargetKind::Player, {80.0f, 900.0f, 75.0f, 40.0f}},
        };
        const auto enemy = EarliestHit({100.0f, 200.0f}, {100.0f, 1000.0f}, SHOT_HALF, Team::Enemy, targets);
        Check(enemy && targets[enemy->index].id == 2, "an enemy shot passes through invaders and hits the turret");
        const auto mine = EarliestHit({100.0f, 950.0f}, {100.0f, 850.0f}, SHOT_HALF, Team::Player, {targets[1]});
        Check(!mine, "a player shot never hits the player");
        Check(TeamCanHit(Team::Player, TargetKind::Boss) && !TeamCanHit(Team::Enemy, TargetKind::Boss) &&
                  TeamCanHit(Team::Enemy, TargetKind::Barrier) && TeamCanHit(Team::Player, TargetKind::Barrier),
              "both teams hit barriers; only the player hits the boss");
    }

    sitest::Section("Targets that are already destroyed are skipped");
    {
        const std::vector<Target> targets = {
            {1, TargetKind::Barrier, {94.0f, 600.0f, 14.0f, 14.0f}},
            {2, TargetKind::Barrier, {94.0f, 400.0f, 14.0f, 14.0f}},
        };
        const auto hit = EarliestHit({100.0f, 800.0f}, {100.0f, 100.0f}, SHOT_HALF, Team::Player, targets,
                                     [](const Target &t) { return t.id != 1; });
        Check(hit && targets[hit->index].id == 2, "a destroyed cell is a real gap: the shot goes on to the next one");
    }

    sitest::Section("The same first hit at any frame rate");
    {
        std::vector<Target> column;
        for (int i = 0; i < 6; ++i) column.push_back({static_cast<engine::ObjectId>(i + 1), TargetKind::Barrier, {94.0f, 300.0f + 14.0f * i, 14.0f, 14.0f}});
        auto firstHit = [&](float dt) {
            Vec2 p = {100.0f, 900.0f};
            for (int i = 0; i < 10000; ++i) {
                const Vec2 next = {p.x, p.y - 1150.0f * dt};
                if (auto hit = EarliestHit(p, next, SHOT_HALF, Team::Player, column)) return column[hit->index].id;
                p = next;
            }
            return engine::ObjectId{0};
        };
        Check(firstHit(1.0f / 30.0f) == 6 && firstHit(1.0f / 240.0f) == 6 && firstHit(0.05f) == 6,
              "a shot from below always stops at the lowest cell, at 30, 240 and 20 fps");
    }

    sitest::Section("A moving target's frame box");
    {
        const Rect a = {100.0f, 900.0f, 75.0f, 40.0f}, b = {300.0f, 900.0f, 75.0f, 40.0f};
        const Rect u = Union(a, b);
        Check(Near(u.x, 100.0f) && Near(u.Right(), 375.0f) && Near(u.y, 900.0f) && Near(u.h, 40.0f),
              "covers both positions, so a shot between them cannot be dashed over");
        float t = 0.0f;
        Check(!SweepBox({237.0f, 860.0f}, {237.0f, 960.0f}, SHOT_HALF, a, t) && !SweepBox({237.0f, 860.0f}, {237.0f, 960.0f}, SHOT_HALF, b, t) &&
                  SweepBox({237.0f, 860.0f}, {237.0f, 960.0f}, SHOT_HALF, u, t),
              "a shot falling between the start and end of a dash misses both boxes but hits the frame box");
    }

    return sitest::Finish("si_sweep_test");
}
