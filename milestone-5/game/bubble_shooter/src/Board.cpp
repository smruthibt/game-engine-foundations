#include "Board.hpp"

#include <algorithm>
#include <deque>

namespace bubble {

Board::Board(engine::World &w, HexGrid g) : world(w), grid(g), ids(static_cast<size_t>(g.CellCount()), engine::NO_OBJECT) {}

engine::ObjectId Board::IdAt(Cell c) const {
    const int index = grid.Index(c);
    return index < 0 ? engine::NO_OBJECT : ids[static_cast<size_t>(index)];
}

const Bubble *Board::At(Cell c) const {
    const engine::ObjectId id = IdAt(c);
    if (id == engine::NO_OBJECT) return nullptr;
    const engine::GameObject *object = world.Find(id);
    return object ? object->Get<Bubble>() : nullptr;
}

Bubble *Board::At(Cell c) {
    const engine::ObjectId id = IdAt(c);
    if (id == engine::NO_OBJECT) return nullptr;
    engine::GameObject *object = world.Find(id);
    return object ? object->Get<Bubble>() : nullptr;
}

bool Board::Place(Cell c, engine::ObjectId id) {
    const int index = grid.Index(c);
    if (index < 0 || id == engine::NO_OBJECT || ids[static_cast<size_t>(index)] != engine::NO_OBJECT) return false;
    ids[static_cast<size_t>(index)] = id;
    ++count;
    return true;
}

engine::ObjectId Board::Remove(Cell c) {
    const int index = grid.Index(c);
    if (index < 0) return engine::NO_OBJECT;
    const engine::ObjectId id = ids[static_cast<size_t>(index)];
    if (id == engine::NO_OBJECT) return id;
    ids[static_cast<size_t>(index)] = engine::NO_OBJECT;
    --count;
    world.Destroy(id);   // deferred: the slot returns at the World's Flush
    return id;
}

void Board::Reset() {
    std::fill(ids.begin(), ids.end(), engine::NO_OBJECT);
    count = 0;
}

std::vector<Cell> Board::OccupiedCells() const {
    std::vector<Cell> cells;
    for (int i = 0; i < grid.CellCount(); ++i) {
        if (ids[static_cast<size_t>(i)] != engine::NO_OBJECT) cells.push_back(grid.CellAt(i));
    }
    return cells;
}

std::vector<int> Board::ColorsPresent() const {
    bool seen[COLOR_COUNT] = {};
    for (const Cell &c : OccupiedCells()) {
        const Bubble *b = At(c);
        if (b && b->kind == BubbleKind::Normal && b->color >= 0 && b->color < COLOR_COUNT) seen[b->color] = true;
    }
    std::vector<int> colors;
    for (int i = 0; i < COLOR_COUNT; ++i) {
        if (seen[i]) colors.push_back(i);
    }
    return colors;
}

bool Board::HasOnlySpecials() const { return count > 0 && ColorsPresent().empty(); }

float Board::LowestBottom(const Layout &layout) const {
    float lowest = layout.ceilingY;
    for (const Cell &c : OccupiedCells()) lowest = std::max(lowest, grid.Center(c, layout).y + layout.radius);
    return lowest;
}

engine::GameObject *Board::Spawn(Cell c, BubbleKind kind, int color, int armor) {
    if (!grid.InBounds(c) || Occupied(c)) return nullptr;
    engine::GameObject *object = world.TryCreate("bubble");   // nullptr: the hard-limited pool is full
    if (!object) return nullptr;
    object->Add<engine::Transform>(0.0f, 0.0f, BUBBLE_DIAMETER, BUBBLE_DIAMETER);
    object->Add<engine::Renderable>(SDL_Color{255, 255, 255, 255}, 5);
    object->Add<Bubble>(kind, color, armor, c);
    Place(c, object->Id());
    return object;
}

bool Board::Load(const std::vector<std::string> &rows) {
    for (int r = 0; r < static_cast<int>(rows.size()) && r < grid.Rows(); ++r) {
        const std::string &line = rows[static_cast<size_t>(r)];
        for (int col = 0; col < grid.ColsInRow(r) && col < static_cast<int>(line.size()); ++col) {
            const char ch = line[static_cast<size_t>(col)];
            BubbleKind kind = BubbleKind::Normal;
            int color = 0, armor = 0;
            switch (ch) {
            case 'R': color = 0; break;
            case 'G': color = 1; break;
            case 'B': color = 2; break;
            case 'Y': color = 3; break;
            case '#': kind = BubbleKind::Armored; armor = ARMOR_HP; break;
            case '*': kind = BubbleKind::Bomb; break;
            default: continue;   // '.', ' ' and anything else: empty
            }
            if (!Spawn(Cell{r, col}, kind, color, armor)) return false;
        }
    }
    return true;
}

// --- rules -------------------------------------------------------------------------

std::vector<Cell> SameColorGroup(const Board &board, Cell start) {
    std::vector<Cell> group;
    const Bubble *first = board.At(start);
    if (!first || first->kind != BubbleKind::Normal) return group;
    const HexGrid &grid = board.Grid();
    std::vector<bool> seen(static_cast<size_t>(grid.CellCount()), false);
    std::deque<Cell> open{start};
    seen[static_cast<size_t>(grid.Index(start))] = true;
    while (!open.empty()) {
        const Cell c = open.front();
        open.pop_front();
        group.push_back(c);
        Cell around[6];
        const int n = grid.Neighbors(c, around);
        for (int i = 0; i < n; ++i) {
            const size_t index = static_cast<size_t>(grid.Index(around[i]));
            if (seen[index]) continue;
            const Bubble *b = board.At(around[i]);
            if (!b || b->kind != BubbleKind::Normal || b->color != first->color) continue;
            seen[index] = true;
            open.push_back(around[i]);
        }
    }
    std::sort(group.begin(), group.end());
    return group;
}

std::vector<Cell> FloatingCells(const Board &board) {
    const HexGrid &grid = board.Grid();
    std::vector<bool> anchored(static_cast<size_t>(grid.CellCount()), false);
    std::deque<Cell> open;
    for (int col = 0; col < grid.ColsInRow(0); ++col) {
        const Cell c{0, col};
        if (board.Occupied(c)) {
            anchored[static_cast<size_t>(grid.Index(c))] = true;
            open.push_back(c);
        }
    }
    while (!open.empty()) {
        const Cell c = open.front();
        open.pop_front();
        Cell around[6];
        const int n = grid.Neighbors(c, around);
        for (int i = 0; i < n; ++i) {
            const size_t index = static_cast<size_t>(grid.Index(around[i]));
            if (anchored[index] || !board.Occupied(around[i])) continue;
            anchored[index] = true;
            open.push_back(around[i]);
        }
    }
    std::vector<Cell> floating;
    for (const Cell &c : board.OccupiedCells()) {
        if (!anchored[static_cast<size_t>(grid.Index(c))]) floating.push_back(c);
    }
    return floating;
}

namespace {

bool Supported(const Board &board, Cell c) {
    if (c.row == 0) return true;   // hangs from the ceiling
    Cell around[6];
    const int n = board.Grid().Neighbors(c, around);
    for (int i = 0; i < n; ++i) {
        if (board.Occupied(around[i])) return true;
    }
    return false;
}

bool Legal(const Board &board, Cell c) { return board.Grid().InBounds(c) && !board.Occupied(c) && Supported(board, c); }

std::optional<Cell> Closest(const Board &board, const Layout &layout, engine::Vec2 p, const std::vector<Cell> &candidates) {
    std::optional<Cell> best;
    float bestDistance = 0.0f;
    for (const Cell &c : candidates) {
        if (!Legal(board, c)) continue;
        const float d = DistanceSq(board.Grid().Center(c, layout), p);
        if (!best || d < bestDistance || (d == bestDistance && c < *best)) {
            best = c;
            bestDistance = d;
        }
    }
    return best;
}

} // namespace

std::optional<Cell> ChooseAttachCell(const Board &board, const Layout &layout, engine::Vec2 contact,
                                     std::optional<Cell> hitCell) {
    const HexGrid &grid = board.Grid();
    std::vector<Cell> first;
    const Cell under = grid.Nearest(contact, layout);
    first.push_back(under);
    if (hitCell && grid.InBounds(*hitCell)) {
        for (const Cell &c : grid.NeighborCandidates(*hitCell)) first.push_back(c);
    } else {
        // The ceiling: row 0 around where the shot arrived.
        const Cell top = grid.Nearest(engine::Vec2{contact.x, layout.ceilingY + layout.radius}, layout);
        first.push_back(top);
        for (const Cell &c : grid.NeighborCandidates(top)) first.push_back(c);
    }
    if (std::optional<Cell> best = Closest(board, layout, contact, first)) return best;

    // Crowded: every cell next to the contact is taken. Any legal cell
    // within two diameters of the projectile, nearest first.
    std::vector<Cell> wider;
    const float reach = 2.0f * BUBBLE_DIAMETER;
    for (int i = 0; i < grid.CellCount(); ++i) {
        const Cell c = grid.CellAt(i);
        if (DistanceSq(grid.Center(c, layout), contact) <= reach * reach) wider.push_back(c);
    }
    return Closest(board, layout, contact, wider);
}

BlastResult ChainBlast(const Board &board, const std::vector<Cell> &fuses, const std::vector<Cell> &blastCenters) {
    const HexGrid &grid = board.Grid();
    BlastResult result;
    std::set<Cell> exploded;
    std::deque<Cell> pending;
    auto blast = [&](Cell center) {
        Cell around[6];
        const int n = grid.Neighbors(center, around);
        for (int i = 0; i < n; ++i) {
            const Bubble *b = board.At(around[i]);
            if (!b) continue;
            result.removed.insert(around[i]);
            if (b->kind == BubbleKind::Bomb && !exploded.count(around[i])) pending.push_back(around[i]);
        }
    };
    for (const Cell &c : fuses) {
        const Bubble *b = board.At(c);
        if (b && b->kind == BubbleKind::Bomb) pending.push_back(c);
    }
    for (const Cell &c : blastCenters) blast(c);
    while (!pending.empty()) {
        const Cell bomb = pending.front();
        pending.pop_front();
        if (!exploded.insert(bomb).second) continue;   // each bomb explodes once
        ++result.bombsExploded;
        result.removed.insert(bomb);
        blast(bomb);
    }
    return result;
}

} // namespace bubble
