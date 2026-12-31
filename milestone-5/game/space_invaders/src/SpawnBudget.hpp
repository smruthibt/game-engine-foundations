#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace si {

// What a pooled GameObject is for. Every object the game makes belongs to
// exactly one category, and each category owns a fixed share of the World's
// GameObject pool. The shares add up to the pool's size, so the mandatory
// categories (player, invaders, boss, barriers, shots, pickups) can never be
// starved by the optional one (effects): an effect that finds its share full
// is skipped, and a shot that finds its share full is refused without
// touching the weapon's state.
enum class Category : uint8_t { Player, Invader, Boss, Barrier, PlayerShot, EnemyShot, Pickup, Effect, Count };
constexpr size_t CATEGORY_COUNT = static_cast<size_t>(Category::Count);
const char *CategoryName(Category c);

struct Capacities {
    std::array<size_t, CATEGORY_COUNT> share{};

    size_t &operator[](Category c) { return share[static_cast<size_t>(c)]; }
    size_t operator[](Category c) const { return share[static_cast<size_t>(c)]; }
    size_t Total() const;

    // The planned maximum of each, simultaneously alive (see README "Pools").
    static Capacities Default();
};

// Counts slots per category the way the World's pool sees them. A destroyed
// object keeps its pool slot until World::Flush(), so Release() moves it to
// "pending" and only OnFlush() frees it. Room() is therefore exact: when it
// says yes and the World pool was reserved with Capacities::Total(), the
// World's TryCreate() has a slot for it.
class SpawnBudget {
public:
    explicit SpawnBudget(const Capacities &caps = Capacities::Default()) : caps(caps) {}

    bool Room(Category c, size_t n = 1) const { return Held(c) + n <= caps[c]; }
    void Acquire(Category c);
    void Release(Category c);   // destroyed: its slot frees at the next Flush
    void OnFlush();             // World::Flush() ran: pending slots are free
    void NoteRefused(Category c) { ++refused[Index(c)]; }
    void Reset();               // everything was destroyed and flushed

    size_t Live(Category c) const { return live[Index(c)]; }
    size_t Pending(Category c) const { return pending[Index(c)]; }
    size_t Held(Category c) const { return live[Index(c)] + pending[Index(c)]; }
    size_t Peak(Category c) const { return peak[Index(c)]; }
    size_t Refused(Category c) const { return refused[Index(c)]; }
    size_t Capacity(Category c) const { return caps[c]; }
    size_t TotalHeld() const;
    const Capacities &Caps() const { return caps; }

private:
    static size_t Index(Category c) { return static_cast<size_t>(c); }
    Capacities caps;
    std::array<size_t, CATEGORY_COUNT> live{}, pending{}, peak{}, refused{};
};

} // namespace si
