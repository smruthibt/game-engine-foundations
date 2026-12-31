#include "Sweep.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace si {

bool TeamCanHit(Team team, TargetKind kind) {
    if (kind == TargetKind::Barrier) return true;
    if (team == Team::Player) return kind == TargetKind::Invader || kind == TargetKind::Boss;
    return kind == TargetKind::Player;
}

bool SweepBox(Vec2 from, Vec2 to, Vec2 half, const Rect &target, float &tHit) {
    // Minkowski sum: grow the target by the shot's half extents and trace the
    // shot's centre as a ray through it (the slab method).
    const float minX = target.Left() - half.x, maxX = target.Right() + half.x;
    const float minY = target.Top() - half.y, maxY = target.Bottom() + half.y;
    const float d[2] = {to.x - from.x, to.y - from.y};
    const float p[2] = {from.x, from.y};
    const float lo[2] = {minX, minY};
    const float hi[2] = {maxX, maxY};

    float enter = -std::numeric_limits<float>::infinity();
    float exit = std::numeric_limits<float>::infinity();
    for (int axis = 0; axis < 2; ++axis) {
        if (std::fabs(d[axis]) < 1e-9f) {
            // Not moving on this axis: it must already be strictly inside the slab.
            if (p[axis] <= lo[axis] || p[axis] >= hi[axis]) return false;
            continue;
        }
        float t1 = (lo[axis] - p[axis]) / d[axis];
        float t2 = (hi[axis] - p[axis]) / d[axis];
        if (t1 > t2) std::swap(t1, t2);
        enter = std::max(enter, t1);
        exit = std::min(exit, t2);
    }
    // enter == exit is a graze along an edge or corner: no overlap area.
    if (!(enter < exit) || exit <= 0.0f || enter > 1.0f) return false;
    tHit = std::max(enter, 0.0f);
    return true;
}

std::optional<Hit> EarliestHit(Vec2 from, Vec2 to, Vec2 half, Team team, const std::vector<Target> &targets,
                               const std::function<bool(const Target &)> &alive) {
    std::optional<Hit> best;
    for (size_t i = 0; i < targets.size(); ++i) {
        const Target &target = targets[i];
        if (!TeamCanHit(team, target.kind)) continue;
        float t = 0.0f;
        if (!SweepBox(from, to, half, target.box, t)) continue;
        if (best) {
            const Target &current = targets[best->index];
            const bool sooner = t < best->t;
            const bool tie = t == best->t;
            const bool inFront = target.kind == TargetKind::Barrier && current.kind != TargetKind::Barrier;
            const bool sameRank = (target.kind == TargetKind::Barrier) == (current.kind == TargetKind::Barrier);
            if (!(sooner || (tie && (inFront || (sameRank && target.id < current.id))))) continue;
        }
        // Liveness is checked last: only for a target that would actually win.
        if (alive && !alive(target)) continue;
        best = Hit{i, t};
    }
    return best;
}

Rect Union(const Rect &a, const Rect &b) {
    const float left = std::min(a.Left(), b.Left());
    const float top = std::min(a.Top(), b.Top());
    const float right = std::max(a.Right(), b.Right());
    const float bottom = std::max(a.Bottom(), b.Bottom());
    return {left, top, right - left, bottom - top};
}

} // namespace si
