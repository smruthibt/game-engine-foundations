#pragma once

// Formation rules: game-specific, pure logic, no World and no SDL, so the
// tests can drive them with plain numbers.

#include "engine/GameObject.hpp"   // ObjectId

#include <vector>

namespace si {

// One surviving invader, as the formation sees it.
struct FormationMember {
    engine::ObjectId id = engine::NO_OBJECT;
    int column = 0;
    int row = 0;   // 0 is the top row
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};

// The box around the SURVIVORS only. An empty edge column therefore never
// keeps the formation from reaching the wall.
struct FormationBounds {
    int alive = 0;
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};
FormationBounds ComputeBounds(const std::vector<FormationMember> &members);
// Grows `bounds` by one survivor's box.
void Include(FormationBounds &bounds, float left, float top, float right, float bottom);

struct FormationMotion {
    int direction = 1;   // +1 right, -1 left
    int descents = 0;    // how many times it has stepped down
};

struct FormationStep {
    float dx = 0.0f;
    float dy = 0.0f;
    bool reversed = false;
};

// One frame of marching. When the move would carry the survivors' box past a
// wall, the overshoot is reflected back (so distance travelled does not depend
// on the frame rate), the direction flips and the formation descends ONCE.
// The next frame moves away from that wall, so a formation can never descend
// twice for one crossing, however large the frame's dt or overshoot was.
FormationStep StepFormation(FormationMotion &motion, const FormationBounds &bounds, float speed, float dt,
                            float fieldLeft, float fieldRight, float descend);

// Marching speed for a wave: `base` with the whole formation alive, rising as
// it thins, never above `max`.
float FormationSpeed(float base, float max, int alive, int total);

// Indices (into `members`) of the exposed bottom invader of every column that
// still has one. Only these may fire, so a shot never starts behind (above) a
// friendly ship in its own column.
std::vector<size_t> ExposedShooters(const std::vector<FormationMember> &members);

} // namespace si
