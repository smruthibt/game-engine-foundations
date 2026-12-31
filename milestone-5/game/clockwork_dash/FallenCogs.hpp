#pragma once

#include "Game.hpp"
#include "engine/EventManager.hpp"

#include <map>
#include <string>
#include <vector>

namespace clockwork {

// Fallen cogs: Clockwork Dash's own use of the event system. A crash helps whoever comes
// after it.
//   - Every "death" drops a brass cog where the runner fell (above the pit, for a fall),
//     and raises "cog_drop" with the cog's centre (x, y).
//   - The same handler schedules a "cog_rust" for rustSeconds later on the manager's
//     Timeline. When it is due, the cog rusts away. A paused game holds it, like a spawn.
//   - The first racing runner to touch a cog takes it: the pending "cog_rust" is
//     cancelled, the cog is removed, the runner gets COG_BOOST_SECONDS of the potion's
//     boost (never less than it already has), and "cog_taken" is raised.
// Cogs are networked objects with a Cog component, so clients see them through the
// world snapshots and replays record them. Whoever simulates the race makes one of
// these: practice and the server. ServerRaceNetwork turns the three events into
// "race_notice"s for the clients, and the replay names them as it plays.
inline constexpr const char *COG_DROP = "cog_drop";
inline constexpr const char *COG_TAKEN = "cog_taken";
inline constexpr const char *COG_RUST = "cog_rust";
inline constexpr int MAX_COGS = 12; // on the course at once; more deaths drop none until one goes

class FallenCogs {
public:
    // Make it after the RaceEvents, so its death handler runs once the runner is down.
    FallenCogs(engine::EventManager &manager, engine::World &world, engine::ObjectFilter owns = {},
               double rustSeconds = COG_RUST_SECONDS);
    ~FallenCogs();
    FallenCogs(const FallenCogs &) = delete;
    FallenCogs &operator=(const FallenCogs &) = delete;

    // After each Step(), with the world locked: a racing runner touching a cog takes it.
    void Update();

private:
    void Drop(engine::GameObject &runner);
    void Take(engine::GameObject &cog, engine::GameObject &runner);

    engine::EventManager &manager;
    engine::World &world;
    engine::ObjectFilter owns;
    double rustSeconds;
    std::map<engine::ObjectId, uint64_t> rusting; // cog -> its pending "cog_rust", to cancel it
    std::vector<engine::EventManager::HandlerId> handlers;
};

// What a "cog_taken" event, or the server's notice of one, says to the player `me`:
// "YOU GRABBED P2'S COG", "P1 GRABBED YOUR COG", "YOU TOOK BACK YOUR OWN COG".
std::string CogNews(const engine::Event &taken, int me);

} // namespace clockwork
