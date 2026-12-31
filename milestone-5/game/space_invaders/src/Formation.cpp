#include "Formation.hpp"

#include <algorithm>
#include <map>

namespace si {

void Include(FormationBounds &b, float left, float top, float right, float bottom) {
    if (b.alive == 0) {
        b.left = left;
        b.top = top;
        b.right = right;
        b.bottom = bottom;
    } else {
        b.left = std::min(b.left, left);
        b.top = std::min(b.top, top);
        b.right = std::max(b.right, right);
        b.bottom = std::max(b.bottom, bottom);
    }
    ++b.alive;
}

FormationBounds ComputeBounds(const std::vector<FormationMember> &members) {
    FormationBounds b;
    for (const FormationMember &m : members) Include(b, m.left, m.top, m.right, m.bottom);
    return b;
}

FormationStep StepFormation(FormationMotion &motion, const FormationBounds &bounds, float speed, float dt,
                            float fieldLeft, float fieldRight, float descend) {
    FormationStep step;
    if (bounds.alive == 0 || dt <= 0.0f || speed <= 0.0f) return step;

    const float width = bounds.right - bounds.left;
    const float span = std::max(0.0f, (fieldRight - fieldLeft) - width);   // room to travel
    step.dx = static_cast<float>(motion.direction) * speed * dt;

    if (motion.direction > 0 && bounds.right + step.dx > fieldRight) {
        const float excess = std::min(bounds.right + step.dx - fieldRight, span);
        step.dx = (fieldRight - bounds.right) - excess;   // to the wall, then back by the overshoot
        step.reversed = true;
    } else if (motion.direction < 0 && bounds.left + step.dx < fieldLeft) {
        const float excess = std::min(fieldLeft - (bounds.left + step.dx), span);
        step.dx = (fieldLeft - bounds.left) + excess;
        step.reversed = true;
    }

    if (step.reversed) {
        motion.direction = -motion.direction;
        ++motion.descents;
        step.dy = descend;
    }

    // Never leave the field, even for a formation wider than it.
    const float newLeft = bounds.left + step.dx;
    if (newLeft < fieldLeft) step.dx += fieldLeft - newLeft;
    else if (bounds.right + step.dx > fieldRight && width <= fieldRight - fieldLeft) step.dx -= bounds.right + step.dx - fieldRight;
    return step;
}

float FormationSpeed(float base, float max, int alive, int total) {
    if (total <= 0 || alive <= 0) return std::min(base, max);
    const float killed = 1.0f - static_cast<float>(alive) / static_cast<float>(total);
    float speed = base * (1.0f + 2.4f * killed * killed + 0.6f * killed);   // gentle early, steep late
    if (alive <= 3) speed *= 1.25f;
    return std::min(speed, max);
}

std::vector<size_t> ExposedShooters(const std::vector<FormationMember> &members) {
    std::map<int, size_t> lowest;   // column -> member index (columns in order)
    for (size_t i = 0; i < members.size(); ++i) {
        const FormationMember &m = members[i];
        auto it = lowest.find(m.column);
        if (it == lowest.end()) {
            lowest.emplace(m.column, i);
            continue;
        }
        const FormationMember &current = members[it->second];
        if (m.bottom > current.bottom || (m.bottom == current.bottom && m.row > current.row)) it->second = i;
    }
    std::vector<size_t> out;
    out.reserve(lowest.size());
    for (const auto &entry : lowest) out.push_back(entry.second);
    return out;
}

} // namespace si
