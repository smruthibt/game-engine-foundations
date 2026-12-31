#include "ShotPhysics.hpp"

#include <cmath>
#include <limits>

namespace bubble {

engine::Vec2 AimDirection(float angle) { return {std::sin(angle), -std::cos(angle)}; }

namespace {

constexpr float INF = std::numeric_limits<float>::infinity();
// A leg shorter than this after a reflection is treated as no movement, so a
// shot grazing a corner cannot spin in place; the loop is bounded as well.
constexpr int MAX_LEGS = 64;

// Distance along the ray at which a circle centred at `p` moving along unit
// `d` first comes within `reach` of `c`; INF if it never does. A shot that
// already overlaps a bubble and is still closing on it touches it at once; one
// that overlaps but is moving away does not.
float RayCircle(engine::Vec2 p, engine::Vec2 d, engine::Vec2 c, float reach) {
    const float mx = p.x - c.x, my = p.y - c.y;
    const float b = mx * d.x + my * d.y;
    const float k = mx * mx + my * my - reach * reach;
    if (k <= 0.0f) return b < 0.0f ? 0.0f : INF;
    if (b >= 0.0f) return INF;   // outside and moving away
    const float disc = b * b - k;
    if (disc < 0.0f) return INF;
    const float t = -b - std::sqrt(disc);
    return t < 0.0f ? 0.0f : t;
}

} // namespace

SweepResult Sweep(const Board &board, const Layout &layout, engine::Vec2 start, engine::Vec2 direction,
                  const SweepLimits &limits, std::vector<engine::Vec2> *path) {
    SweepResult result;
    result.position = start;
    result.direction = direction;
    if (path) path->push_back(start);

    const std::vector<Cell> occupied = board.OccupiedCells();
    const float minX = layout.left + layout.radius, maxX = layout.right - layout.radius;
    const float ceiling = layout.ceilingY + layout.radius;

    engine::Vec2 p = start, d = direction;
    float remaining = limits.distance;
    for (int leg = 0; leg < MAX_LEGS && remaining > 0.0f; ++leg) {
        // The earliest bubble contact on this leg (ties: lowest row, then column).
        float tBubble = INF;
        Cell hit;
        for (const Cell &c : occupied) {
            const float t = RayCircle(p, d, board.Grid().Center(c, layout), limits.contactDistance);
            if (t < tBubble) {   // OccupiedCells() is in (row, col) order, so the first wins a tie
                tBubble = t;
                hit = c;
            }
        }
        const float tCeiling = d.y < 0.0f ? std::max(0.0f, (p.y - ceiling) / -d.y) : INF;
        float tWall = INF;
        if (d.x < 0.0f) tWall = std::max(0.0f, (p.x - minX) / -d.x);
        else if (d.x > 0.0f) tWall = std::max(0.0f, (maxX - p.x) / d.x);

        const float tStop = std::min(tBubble, tCeiling);
        // A contact at the same moment as a wall wins: the shot stops there.
        if (tStop <= tWall && tStop <= remaining) {
            p = {p.x + d.x * tStop, p.y + d.y * tStop};
            result.traveled += tStop;
            result.stop = tBubble <= tCeiling ? SweepResult::Stop::Bubble : SweepResult::Stop::Ceiling;
            result.cell = hit;
            break;
        }
        if (tWall <= remaining) {
            p = {p.x + d.x * tWall, p.y + d.y * tWall};
            // Exactly on the wall line, so floating-point drift can never leave it outside.
            p.x = d.x < 0.0f ? minX : maxX;
            result.traveled += tWall;
            remaining -= tWall;
            if (path) path->push_back(p);
            if (result.bounces >= limits.maxBounces) {
                result.stop = SweepResult::Stop::BounceLimit;
                break;
            }
            d.x = -d.x;   // mirror reflection: the angle in is the angle out
            ++result.bounces;
            continue;
        }
        p = {p.x + d.x * remaining, p.y + d.y * remaining};
        result.traveled += remaining;
        remaining = 0.0f;
    }
    result.position = p;
    result.direction = d;
    if (path) path->push_back(p);
    return result;
}

} // namespace bubble
