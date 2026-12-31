#pragma once

// The board: a grid index from cell to the id of the GameObject attached
// there, over an engine World that owns the objects.
//
// The World owns every bubble (pooled GameObjects with a Bubble component).
// The board stores only ObjectIds - stable handles - never pointers, because
// World::Destroy is deferred and a pointer would dangle after the next
// Flush(). A removed bubble leaves the index at once (so matching,
// connectivity and the defeat check stop seeing it immediately) and its slot
// returns to the pool at the World's Flush.
//
// The rule algorithms - same-colour groups, ceiling connectivity, choosing
// an attachment cell, bomb chains - are plain functions of the board, so the
// tests can run them on small predefined boards.

#include "HexGrid.hpp"

#include "engine/World.hpp"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace bubble {

class Board {
public:
    Board(engine::World &world, HexGrid grid = HexGrid());

    const HexGrid &Grid() const { return grid; }
    engine::World &GetWorld() { return world; }

    engine::ObjectId IdAt(Cell c) const;
    bool Occupied(Cell c) const { return IdAt(c) != engine::NO_OBJECT; }
    // The bubble at a cell, or nullptr. Valid until the World's next Flush.
    const Bubble *At(Cell c) const;
    Bubble *At(Cell c);

    // Records `id` at an empty, in-bounds cell. Refuses (false) an occupied
    // or out-of-bounds cell: the index is never overwritten.
    bool Place(Cell c, engine::ObjectId id);
    // Takes the cell out of the index and destroys its object (deferred).
    // Returns the id that was there.
    engine::ObjectId Remove(Cell c);
    // Forgets everything without touching the World (the World is cleared
    // separately on restart).
    void Reset();

    int Count() const { return count; }
    std::vector<Cell> OccupiedCells() const;   // row by row
    // The ordinary colours still on the board, ascending.
    std::vector<int> ColorsPresent() const;
    bool HasOnlySpecials() const;

    // The lowest point of any attached bubble (its bottom edge), or the
    // ceiling if the board is empty.
    float LowestBottom(const Layout &layout) const;

    // A predefined board, one string per row (see README, "Test boards"):
    //   R G B Y  the four colours      # armored      * bomb      . or space  empty
    // Odd rows have one fewer cell; extra characters are ignored. Creates the
    // pooled objects in the World. Returns false if the pool ran out.
    bool Load(const std::vector<std::string> &rows);

    // Creates one pooled bubble object at a cell. nullptr when the cell is
    // taken or the World's pool is full (nothing changes then).
    engine::GameObject *Spawn(Cell c, BubbleKind kind, int color, int armor);

private:
    engine::World &world;
    HexGrid grid;
    std::vector<engine::ObjectId> ids;   // by HexGrid::Index
    int count = 0;
};

// --- rules -------------------------------------------------------------------------

// The cells of ordinary bubbles of `start`'s colour connected to it (including
// it). Armored and bomb bubbles never belong to a group. Empty if `start` is
// not an ordinary bubble.
std::vector<Cell> SameColorGroup(const Board &board, Cell start);

// Every occupied cell NOT connected (through occupied cells) to row 0, which
// hangs from the ceiling. These drop.
std::vector<Cell> FloatingCells(const Board &board);

// Where a projectile that touched `hitCell` (or the ceiling, when hitCell is
// empty) at `contact` comes to rest. Only empty, in-bounds cells that are
// supported - in row 0, or next to an occupied cell - qualify. The nearest
// to the projectile's centre wins; ties go to the lower row, then column, so
// the choice is deterministic. Looks at the touched cell's neighbours and the
// cell under the projectile first, then any cell within two diameters.
// nullopt when there is no legal cell at all: the shot fizzles.
std::optional<Cell> ChooseAttachCell(const Board &board, const Layout &layout, engine::Vec2 contact,
                                     std::optional<Cell> hitCell);

// Bomb chain reaction. Each bomb in `fuses` explodes once, removing every
// bubble in its six neighbouring cells - armored ones whatever their armor -
// and itself; a bomb caught in a blast explodes in turn. `blastCenters`
// holds cells (empty or not) that blast their neighbours without being a
// bomb themselves: where a bomb shot lands. Returns every cell removed, and
// how many bombs exploded.
struct BlastResult {
    std::set<Cell> removed;
    int bombsExploded = 0;
};
BlastResult ChainBlast(const Board &board, const std::vector<Cell> &fuses, const std::vector<Cell> &blastCenters = {});

} // namespace bubble
