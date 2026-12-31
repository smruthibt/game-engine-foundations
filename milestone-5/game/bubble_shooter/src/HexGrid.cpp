#include "HexGrid.hpp"

#include <algorithm>
#include <cmath>

namespace bubble {

float DistanceSq(engine::Vec2 a, engine::Vec2 b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return dx * dx + dy * dy;
}

float Distance(engine::Vec2 a, engine::Vec2 b) { return std::sqrt(DistanceSq(a, b)); }

int HexGrid::CellCount() const {
    const int even = (rows + 1) / 2, odd = rows / 2;
    return even * cols + odd * (cols - 1);
}

int HexGrid::Index(Cell c) const {
    if (!InBounds(c)) return -1;
    // Pairs of rows (even + odd) hold 2*cols - 1 cells.
    const int pairs = c.row / 2;
    int index = pairs * (2 * cols - 1);
    if (c.row % 2 == 1) index += cols;
    return index + c.col;
}

Cell HexGrid::CellAt(int index) const {
    if (index < 0 || index >= CellCount()) return Cell{};
    const int pair = 2 * cols - 1;
    const int row = (index / pair) * 2;
    int rest = index % pair;
    if (rest < cols) return Cell{row, rest};
    return Cell{row + 1, rest - cols};
}

std::array<Cell, 6> HexGrid::NeighborCandidates(Cell c) const {
    const int r = c.row, k = c.col;
    if (r % 2 == 0) {
        return {Cell{r, k - 1}, Cell{r, k + 1}, Cell{r - 1, k - 1}, Cell{r - 1, k}, Cell{r + 1, k - 1}, Cell{r + 1, k}};
    }
    return {Cell{r, k - 1}, Cell{r, k + 1}, Cell{r - 1, k}, Cell{r - 1, k + 1}, Cell{r + 1, k}, Cell{r + 1, k + 1}};
}

int HexGrid::Neighbors(Cell c, Cell out[6]) const {
    int n = 0;
    for (const Cell &candidate : NeighborCandidates(c)) {
        if (InBounds(candidate)) out[n++] = candidate;
    }
    return n;
}

bool HexGrid::AreNeighbors(Cell a, Cell b) const {
    for (const Cell &candidate : NeighborCandidates(a)) {
        if (candidate == b) return InBounds(a) && InBounds(b);
    }
    return false;
}

engine::Vec2 HexGrid::Center(Cell c, const Layout &layout) const {
    const float shift = (c.row % 2 == 0) ? 0.0f : layout.radius;
    return {layout.left + layout.radius + shift + static_cast<float>(c.col) * 2.0f * layout.radius,
            layout.ceilingY + layout.radius + static_cast<float>(c.row) * layout.rowHeight};
}

Cell HexGrid::Nearest(engine::Vec2 p, const Layout &layout) const {
    const int approxRow = static_cast<int>(std::lround((p.y - layout.ceilingY - layout.radius) / layout.rowHeight));
    Cell best;
    float bestDistance = 0.0f;
    for (int row = std::max(0, approxRow - 1); row <= std::min(rows - 1, approxRow + 1); ++row) {
        for (int col = 0; col < ColsInRow(row); ++col) {
            const Cell c{row, col};
            const float d = DistanceSq(Center(c, layout), p);
            if (!best.Valid() || d < bestDistance) {   // strict: the first (lowest row, col) wins ties
                best = c;
                bestDistance = d;
            }
        }
    }
    if (!best.Valid()) {   // far outside the grid: clamp to the nearest row
        const int row = std::clamp(approxRow, 0, rows - 1);
        int col = static_cast<int>(std::lround((p.x - layout.left - layout.radius) / (2.0f * layout.radius)));
        best = Cell{row, std::clamp(col, 0, ColsInRow(row) - 1)};
    }
    return best;
}

} // namespace bubble
