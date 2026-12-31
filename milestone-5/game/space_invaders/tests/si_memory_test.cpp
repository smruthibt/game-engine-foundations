// Memory: the game really runs on the engine's pools. The GameObject pool is
// a hard limit; component pools never overflow; optional effects cannot
// starve shots; a refused volley consumes nothing; deferred destruction frees
// slots at Flush and they are reused; waves and restarts do not grow memory.
#include "TestHarness.hpp"

#include "engine/Memory.hpp"
#include "engine/World.hpp"

#include <set>
#include <vector>

using namespace si;
using engine::GameObject;
using engine::ObjectId;
using engine::PoolReport;
using sitest::Check;
using sitest::Count;
using sitest::CountShots;
using sitest::Harness;

namespace {

size_t HeapLiveComponents() {
    size_t n = 0;
    for (const PoolReport &r : engine::PoolReports()) n += r.heapLive;
    return n;
}

bool HasReport(const char *name) {
    for (const PoolReport &r : engine::PoolReports()) {
        if (r.name == name) return true;
    }
    return false;
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("Memory and pool verification\n");
    const Capacities caps = Capacities::Default();

    sitest::Section("Pools are reserved before the scene exists");
    {
        Harness h;
        const auto &objects = h.G().GetWorld().Objects();
        Check(objects.Pooled() && !objects.Overflows() && objects.Stats().capacity == caps.Total(),
              "the World's GameObjects: one pool of the planned total, overflow off (a hard limit)", objects.Stats().capacity);
        Check(objects.Stats().inUse == 0 && h.G().GetWorld().Count() == 0, "and nothing in it yet on the title screen");
        Check(HasReport("Transform") && HasReport("Renderable") && HasReport("RigidBody") && HasReport("Invader") &&
                  HasReport("Projectile") && HasReport("BarrierCell") && HasReport("Effect") && HasReport("Pickup"),
              "engine and game component pools are all reserved (and listed by PoolReports)");
        Check(engine::PoolReportOf<engine::Transform>().stats.capacity >= caps.Total() &&
                  engine::PoolReportOf<Projectile>().stats.capacity >= caps[Category::PlayerShot] + caps[Category::EnemyShot] &&
                  engine::PoolReportOf<Effect>().stats.capacity >= caps[Category::Effect],
              "each component pool can hold one per object that may carry it");
    }

    sitest::Section("Gameplay objects all come from the pools");
    {
        Harness h(Config{});
        h.ToPlaying();
        h.Press(SDL_SCANCODE_SPACE);
        h.Run(8.0);
        const auto &objects = h.G().GetWorld().Objects();
        Check(objects.Stats().inUse == h.G().GetWorld().Count() && objects.HeapTotal() == 0,
              "every live GameObject is in a pool slot; none was ever made with new", objects.Stats().inUse, objects.HeapTotal());
        Check(HeapLiveComponents() == 0, "and no component of any type fell back to the heap");
        Check(engine::PoolReportOf<engine::Transform>().stats.inUse == h.G().GetWorld().Count(),
              "one pooled Transform per live object");
        Check(h.G().Budget().TotalHeld() == objects.Stats().inUse, "the game's budget agrees with the pool, slot for slot",
              h.G().Budget().TotalHeld(), objects.Stats().inUse);
        Check(h.G().Stats().shotsFired > 0 && engine::PoolReportOf<Projectile>().stats.peak > 0, "shots really went through the projectile pool");
    }

    sitest::Section("Optional effects cannot starve shots");
    {
        Harness h;
        h.ToPlaying();
        const int made = h.G().DebugExplosion({960.0f, 500.0f}, 500);
        Check(static_cast<size_t>(made) <= caps[Category::Effect] && h.G().Stats().effectsSkipped > 0,
              "a 500-spark explosion gets at most the effects' share; the rest are skipped", made);
        const ObjectId mine = h.G().DebugSpawnProjectile(Team::Player, {960.0f, 900.0f}, {0.0f, -1150.0f});
        const ObjectId theirs = h.G().DebugSpawnProjectile(Team::Enemy, {300.0f, 300.0f}, {0.0f, 300.0f});
        Check(mine != engine::NO_OBJECT && theirs != engine::NO_OBJECT, "with the effect share full, both teams can still fire");
        Check(Count<Invader>(h.G().GetWorld()) == 40, "and the formation is whole");
        h.Run(1.0);
        Check(h.G().Budget().Held(Category::Effect) < caps[Category::Effect], "expired effects give their slots back");
    }

    sitest::Section("A refused volley consumes nothing");
    {
        Config cfg = sitest::Quiet();
        cfg.capacities[Category::PlayerShot] = 2;
        Harness h(cfg);
        h.ToPlaying();
        h.G().DebugSetPlayerX(FIELD_LEFT);   // open sky above: every shot flies the whole field
        h.Press(SDL_SCANCODE_SPACE);
        int most = 0;
        bool readyWhenRefused = true;
        int lastRefused = 0;
        for (int i = 0; i < 240; ++i) {
            h.Step();
            most = std::max(most, CountShots(h.G().GetWorld(), Team::Player));
            if (h.G().Stats().shotsRefused > lastRefused) {
                readyWhenRefused = readyWhenRefused && h.G().FireCooldown() == 0.0f;
                lastRefused = h.G().Stats().shotsRefused;
            }
        }
        Check(most <= 2 && h.G().Stats().shotsRefused > 0, "with room for two shots, never more than two fly", most);
        Check(readyWhenRefused, "a refused shot leaves the weapon ready: no cooldown was spent");
        h.Release(SDL_SCANCODE_SPACE);
        h.Run(1.5);
        Check(CountShots(h.G().GetWorld(), Team::Player) == 0, "the shots land or leave");
        h.Press(SDL_SCANCODE_SPACE);
        h.Run(0.15);
        Check(CountShots(h.G().GetWorld(), Team::Player) == 1, "and the next press fires as soon as it arrives (one chord window)");

        h.Release(SDL_SCANCODE_SPACE);
        h.Run(1.5);
        h.G().DebugSpawnPickup(PickupKind::Spread, h.G().PlayerBox().Center());
        h.Run(0.1);
        const int fired = h.G().Stats().shotsFired;
        h.Press(SDL_SCANCODE_SPACE);
        h.Run(1.0);
        Check(h.G().GetUpgrades().SpreadActive() && h.G().Stats().shotsFired == fired && CountShots(h.G().GetWorld(), Team::Player) == 0,
              "a three-shot spread volley that cannot fit is refused whole - never a partial volley");
    }

    sitest::Section("A full GameObject pool is handled, not a crash");
    {
        Config cfg = sitest::Quiet();
        // Room for the turret, its ring, its spawn point, wave 1 and its barriers - and one more.
        cfg.worldCapacityOverride = 3 + 40 + 176 + 1;
        Harness h(cfg);
        h.ToPlaying();
        Check(Count<Invader>(h.G().GetWorld()) == 40 && Count<BarrierCell>(h.G().GetWorld()) == 176, "the wave still fits");
        h.Press(SDL_SCANCODE_SPACE);
        h.Run(2.0);
        const auto stats = h.G().GetWorld().Objects().Stats();
        // World::TryCreate checks HasRoom() and returns nullptr without calling
        // Allocate(), so the pool's own `refused` count stays 0: the game counts.
        Check(stats.peak == stats.capacity && stats.inUse <= stats.capacity && h.G().Stats().shotsRefused > 0 &&
                  h.G().Budget().Refused(Category::PlayerShot) > 0,
              "the pool filled up and TryCreate returned nullptr (no exception, no heap); the game counted the refusals",
              stats.peak, h.G().Stats().shotsRefused);
        Check(h.G().Stats().shotsFired > 0 && h.G().Stats().effectsSkipped > 0, "one shot at a time still fires; effects are skipped");
        Check(h.G().Budget().Live(Category::PlayerShot) == static_cast<size_t>(CountShots(h.G().GetWorld(), Team::Player)),
              "the budget still matches the world exactly");
        Check(h.G().GetWorld().Objects().HeapTotal() == 0, "and nothing went to the heap instead");
    }

    sitest::Section("Deferred destruction: a slot is freed at Flush, then reused (engine behaviour the game relies on)");
    {
        engine::World w;
        w.ReserveObjects(4, false);
        GameObject *a = w.TryCreate("a");
        const ObjectId ida = a->Id();
        w.Destroy(ida);
        Check(w.Find(ida) == nullptr && a->IsDestroyed() && w.Objects().Stats().inUse == 1,
              "destroyed: no longer found, but its slot is held until Flush");
        w.Flush();
        Check(w.Objects().Stats().inUse == 0, "Flush frees it");
        GameObject *b = w.TryCreate("b");
        Check(b == a && b->Id() != ida && w.Find(ida) == nullptr, "the next object takes the same slot under a new id; the old id stays gone");
    }

    sitest::Section("Waves and restarts reuse slots; nothing grows");
    {
        Harness h(Config{});
        std::vector<size_t> atStart;
        std::set<ObjectId> oldIds;
        size_t peak = 0;
        for (int round = 0; round < 6; ++round) {
            h.G().Restart();
            h.G().DebugSetLives(99);   // stray enemy fire must not end the round early
            atStart.push_back(h.G().GetWorld().Objects().Stats().inUse);
            for (ObjectId id : oldIds) {
                if (h.G().GetWorld().Find(id)) atStart.push_back(9999);   // an old object survived a restart
            }
            oldIds.clear();
            for (ObjectId id : h.G().GetWorld().Ids()) oldIds.insert(id);
            // Play through every wave: fire, clear, transition; then the boss.
            h.Press(SDL_SCANCODE_SPACE);
            for (int w = 0; w < 3; ++w) {
                h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 5.0);
                h.Run(2.0);
                h.G().DebugKillAllInvaders(true);
                h.RunUntil([&] { return h.G().State() == GameState::WaveIntro; }, 5.0);
            }
            h.RunUntil([&] { return h.G().State() == GameState::Playing; }, 5.0);
            h.Run(12.0);   // the boss's attacks fill the enemy shot pool for a while
            h.Release(SDL_SCANCODE_SPACE);
            peak = std::max(peak, h.G().GetWorld().Objects().Stats().peak);
        }
        bool same = true;
        for (size_t n : atStart) same = same && n == atStart[0];
        Check(same && atStart[0] == 3 + 40 + 176, "after every restart: the same 219 objects in use (no old one left behind)", atStart.back());
        const auto &objects = h.G().GetWorld().Objects();
        Check(peak <= caps.Total() && objects.HeapTotal() == 0 && objects.Overflowed() == 0,
              "six full games: peak within the pool, never a heap object", peak);
        Check(HeapLiveComponents() == 0, "no component pool ever overflowed");
        Check(h.G().Events().Pending() == 0, "the event queue does not grow either");
    }

    return sitest::Finish("si_memory_test");
}
