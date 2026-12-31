// Formation rules: bounds from survivors, reversal with exactly one descent
// per wall, overshoot, frame-rate independence, speed-up limits, and which
// invaders are exposed to fire.
#include "Formation.hpp"
#include "Layout.hpp"
#include "TestHarness.hpp"

#include <functional>
#include <vector>

using namespace si;
using sitest::Check;
using sitest::Near;

namespace {

std::vector<FormationMember> Grid(int rows, int cols, float left, float top,
                                  const std::function<bool(int, int)> &alive = {}) {
    std::vector<FormationMember> out;
    engine::ObjectId id = 1;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c, ++id) {
            if (alive && !alive(r, c)) continue;
            const float x = left + static_cast<float>(c) * INVADER_SPACING_X;
            const float y = top + static_cast<float>(r) * INVADER_SPACING_Y;
            out.push_back(FormationMember{id, c, r, x, y, x + INVADER_W, y + INVADER_H});
        }
    }
    return out;
}

void Move(std::vector<FormationMember> &members, const FormationStep &s) {
    for (FormationMember &m : members) {
        m.left += s.dx;
        m.right += s.dx;
        m.top += s.dy;
        m.bottom += s.dy;
    }
}

struct RunResult {
    int descents;
    float left;
    float top;
};

RunResult Simulate(std::vector<FormationMember> members, float speed, double seconds, float dt) {
    FormationMotion motion;
    const long steps = std::lround(seconds / dt);
    for (long i = 0; i < steps; ++i) {
        const FormationBounds b = ComputeBounds(members);
        Move(members, StepFormation(motion, b, speed, dt, FIELD_LEFT, FIELD_RIGHT, 26.0f));
    }
    const FormationBounds b = ComputeBounds(members);
    return {motion.descents, b.left, b.top};
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Formation verification\n");

    sitest::Section("Bounds come from the survivors only");
    {
        const auto full = Grid(3, 5, 200.0f, 100.0f);
        const FormationBounds b = ComputeBounds(full);
        Check(b.alive == 15 && Near(b.left, 200.0f) && Near(b.right, 200.0f + 4 * INVADER_SPACING_X + INVADER_W),
              "a full 3x5 grid spans its outer columns", b.left, b.right);
        const auto noRight = Grid(3, 5, 200.0f, 100.0f, [](int, int c) { return c != 4; });
        Check(Near(ComputeBounds(noRight).right, 200.0f + 3 * INVADER_SPACING_X + INVADER_W),
              "with the right column gone, the right edge is the next column's", ComputeBounds(noRight).right);
        const auto noLeft = Grid(3, 5, 200.0f, 100.0f, [](int, int c) { return c != 0; });
        Check(Near(ComputeBounds(noLeft).left, 200.0f + INVADER_SPACING_X), "with the left column gone, the left edge moves in");
        const auto noMiddle = Grid(3, 5, 200.0f, 100.0f, [](int, int c) { return c != 2; });
        Check(Near(ComputeBounds(noMiddle).left, b.left) && Near(ComputeBounds(noMiddle).right, b.right),
              "an empty middle column changes nothing");
        const auto noBottom = Grid(3, 5, 200.0f, 100.0f, [](int r, int) { return r != 2; });
        Check(Near(ComputeBounds(noBottom).bottom, 100.0f + INVADER_SPACING_Y + INVADER_H), "and the bottom edge is the lowest survivor's");
        Check(ComputeBounds({}).alive == 0, "no survivors, no bounds");
    }

    sitest::Section("Reversal at a wall, with exactly one descent");
    {
        FormationMotion motion;
        FormationBounds b;
        b.alive = 1;
        b.left = 1400.0f;
        b.right = 1790.0f;   // 10 px from the right wall
        b.top = 100.0f;
        b.bottom = 140.0f;
        const FormationStep s = StepFormation(motion, b, 100.0f, 0.2f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
        Check(s.reversed && motion.direction == -1 && motion.descents == 1 && Near(s.dy, 26.0f),
              "a step past the wall reverses and descends once");
        Check(Near(b.right + s.dx, 1790.0f), "the 10 px overshoot is reflected back (wall at 1800, ends at 1790)", b.right + s.dx);
        b.left += s.dx;
        b.right += s.dx;
        int extra = 0;
        for (int i = 0; i < 100; ++i) {
            const FormationStep n = StepFormation(motion, b, 100.0f, 0.016f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
            extra += n.reversed ? 1 : 0;
            b.left += n.dx;
            b.right += n.dx;
        }
        Check(extra == 0 && motion.descents == 1, "moving away from the wall never descends again", extra);
    }

    sitest::Section("Overshoot of any size cannot descend twice");
    {
        FormationMotion motion;
        FormationBounds b;
        b.alive = 1;
        b.left = 1272.0f;
        b.right = 1700.0f;
        const FormationStep big = StepFormation(motion, b, 300.0f, 2.0f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
        Check(big.reversed && motion.descents == 1 && b.right + big.dx <= FIELD_RIGHT && b.left + big.dx >= FIELD_LEFT,
              "a 600 px step past the wall: one descent, still inside the field", b.right + big.dx);

        FormationMotion stuck;
        FormationBounds outside;
        outside.alive = 1;
        outside.left = 1422.0f;
        outside.right = 1850.0f;   // already past the wall, moving into it
        int descents = 0;
        for (int i = 0; i < 30; ++i) {
            const FormationStep st = StepFormation(stuck, outside, 80.0f, 1.0f / 60.0f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
            descents += st.reversed ? 1 : 0;
            outside.left += st.dx;
            outside.right += st.dx;
        }
        Check(descents == 1 && outside.right <= FIELD_RIGHT, "starting beyond the wall: one descent over 30 frames, then inside", descents);
    }

    sitest::Section("Frame-rate independence over a long march");
    {
        const auto grid = Grid(3, 5, 200.0f, 100.0f);
        const RunResult a = Simulate(grid, 200.0f, 60.0, 1.0f / 30.0f);
        const RunResult b = Simulate(grid, 200.0f, 60.0, 1.0f / 144.0f);
        // 12000 px of travel: first wall after 1172 px, then one every 1252 px.
        Check(a.descents == 9 && b.descents == 9, "60 s at 200 px/s: 9 wall crossings, 9 descents, at 30 and at 144 fps", a.descents,
              b.descents);
        Check(Near(a.left, b.left, 0.5) && Near(a.top, b.top), "and the formation ends in the same place", a.left, b.left);
    }

    sitest::Section("An empty edge column lets the formation reach the wall");
    {
        auto reversalLeft = [](std::vector<FormationMember> members) {
            FormationMotion motion;
            for (int i = 0; i < 100000; ++i) {
                const FormationBounds b = ComputeBounds(members);
                const FormationStep s = StepFormation(motion, b, 120.0f, 1.0f / 120.0f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
                Move(members, s);
                if (s.reversed) return ComputeBounds(members).right + 1.0f;   // the reflected right edge, ~ the wall
            }
            return -1.0f;
        };
        auto leftAtReversal = [](std::vector<FormationMember> members) {
            FormationMotion motion;
            float leftColumn = 0.0f;
            for (int i = 0; i < 100000; ++i) {
                const FormationBounds b = ComputeBounds(members);
                const FormationStep s = StepFormation(motion, b, 120.0f, 1.0f / 120.0f, FIELD_LEFT, FIELD_RIGHT, 26.0f);
                Move(members, s);
                leftColumn = members.front().left;
                if (s.reversed) return leftColumn;
            }
            return -1.0f;
        };
        const auto full = Grid(3, 5, 200.0f, 100.0f);
        const auto lostRight = Grid(3, 5, 200.0f, 100.0f, [](int, int c) { return c != 4; });
        Check(reversalLeft(lostRight) >= FIELD_RIGHT - 2.0f, "the surviving right column turns at the wall itself", reversalLeft(lostRight));
        Check(Near(leftAtReversal(lostRight) - leftAtReversal(full), INVADER_SPACING_X, 2.0),
              "one column further than the full formation did", leftAtReversal(lostRight) - leftAtReversal(full));
    }

    sitest::Section("Speed rises as the formation thins, within its limit");
    {
        const float base = 50.0f, max = 300.0f;
        Check(Near(FormationSpeed(base, max, 40, 40), base), "a full formation marches at the base speed");
        bool monotonic = true, bounded = true;
        float last = 0.0f;
        for (int alive = 40; alive >= 1; --alive) {
            const float v = FormationSpeed(base, max, alive, 40);
            monotonic = monotonic && v >= last - 1e-4f;
            bounded = bounded && v <= max + 1e-4f;
            last = v;
        }
        Check(monotonic, "never slower as invaders fall");
        Check(bounded && FormationSpeed(base, max, 1, 40) <= max, "never faster than the limit, even for the last one", last);
        Check(FormationSpeed(base, max, 20, 40) > base * 1.4f, "half the formation gone: clearly faster", FormationSpeed(base, max, 20, 40));
    }

    sitest::Section("Only the exposed bottom invader of each column fires");
    {
        // col 0 full; col 1 bottom gone; col 2 rows 1 and 3 gone; col 3 empty.
        auto alive = [](int r, int c) {
            if (c == 1) return r != 3;
            if (c == 2) return r != 1 && r != 3;
            if (c == 3) return false;
            return true;
        };
        const auto members = Grid(4, 4, 200.0f, 100.0f, alive);
        const auto exposed = ExposedShooters(members);
        Check(exposed.size() == 3, "one shooter per column that has survivors (the empty column has none)", exposed.size());
        bool rows = exposed.size() == 3 && members[exposed[0]].row == 3 && members[exposed[1]].row == 2 && members[exposed[2]].row == 2;
        Check(rows, "col 0 its row 3; col 1 (bottom gone) row 2; col 2 (gap above) row 2");
        bool nothingBelow = true;
        for (size_t i : exposed) {
            for (const FormationMember &m : members) {
                if (m.column == members[i].column && m.top > members[i].bottom) nothingBelow = false;
            }
        }
        Check(nothingBelow, "no friendly ship is below any shooter in its column, so no shot starts behind one");
        std::vector<FormationMember> shuffled(members.rbegin(), members.rend());
        Check(ExposedShooters(shuffled).size() == 3, "the answer does not depend on the order the invaders are listed in");
    }

    return sitest::Finish("si_formation_test");
}
