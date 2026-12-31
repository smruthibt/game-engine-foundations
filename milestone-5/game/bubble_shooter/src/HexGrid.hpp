#pragma once

// The hex grid: which cells exist, which touch, and where each one is.
//
// Layout ("odd-r" offset coordinates): even rows hold `cols` cells starting
// one radius in from the left wall; odd rows are shifted right by one radius
// and hold `cols - 1`, so every row fits the same board width and no cell
// pokes through a wall. Rows are ROW_HEIGHT apart (a diameter * sqrt(3)/2),
// so every pair of neighbouring centres is exactly one diameter apart.
//
// Neighbours of (r, c):
//   even r: (r, c-1) (r, c+1) (r-1, c-1) (r-1, c) (r+1, c-1) (r+1, c)
//   odd r:  (r, c-1) (r, c+1) (r-1, c)   (r-1, c+1) (r+1, c) (r+1, c+1)
//
// Geometry has one moving part: the ceiling. Descent moves `ceilingY` down
// and every cell centre with it, so drawing, collision, aiming and the defeat
// check all read the same numbers.

#include "BubbleConfig.hpp"
#include "GameComponents.hpp"

#include "engine/Entity.hpp"   // engine::Vec2

#include <array>

namespace bubble {

struct Layout {
    float left = BOARD_LEFT;
    float right = BOARD_RIGHT;
    float ceilingY = BOARD_TOP;
    float radius = BUBBLE_RADIUS;
    float rowHeight = ROW_HEIGHT;
};

class HexGrid {
public:
    explicit HexGrid(int rows = GRID_ROWS, int cols = GRID_COLS) : rows(rows), cols(cols) {}

    int Rows() const { return rows; }
    int Cols() const { return cols; }
    int ColsInRow(int row) const { return (row % 2 == 0) ? cols : cols - 1; }
    bool InBounds(Cell c) const { return c.row >= 0 && c.row < rows && c.col >= 0 && c.col < ColsInRow(c.row); }

    // A dense index for every in-bounds cell, 0..CellCount()-1, row by row.
    int CellCount() const;
    int Index(Cell c) const;
    Cell CellAt(int index) const;

    // The six cells that touch `c`, in-bounds or not (see the table above).
    std::array<Cell, 6> NeighborCandidates(Cell c) const;
    // Only the in-bounds ones; returns how many were written.
    int Neighbors(Cell c, Cell out[6]) const;
    bool AreNeighbors(Cell a, Cell b) const;

    engine::Vec2 Center(Cell c, const Layout &layout) const;
    // The in-bounds cell whose centre is closest to `p` (ties: lower row, then col).
    Cell Nearest(engine::Vec2 p, const Layout &layout) const;

private:
    int rows;
    int cols;
};

float Distance(engine::Vec2 a, engine::Vec2 b);
float DistanceSq(engine::Vec2 a, engine::Vec2 b);

} // namespace bubble
