#include "FallenCogs.hpp"

#include <algorithm>
#include <utility>

namespace clockwork {
using namespace engine;

namespace {
// Racing: past the countdown, not finished, and not down between a death and its spawn.
bool Racing(const GameObject &o) {
    const auto *r = o.Get<Racer>();
    return r && r->countdown <= 0 && !r->finished && !r->down;
}
} // namespace

FallenCogs::FallenCogs(EventManager &m, World &w, ObjectFilter filter, double rust)
    : manager(m), world(w), owns(std::move(filter)), rustSeconds(rust) {
    handlers.push_back(manager.Register(events::DEATH, [this](const Event &e) {
        if (e.remote) return; // a death this process simulated
        GameObject *runner = world.Find(e.GetObject("object"));
        if (runner && runner->Has<Racer>() && (!owns || owns(*runner))) Drop(*runner);
    }));
    handlers.push_back(manager.Register(COG_RUST, [this](const Event &e) {
        const ObjectId id = e.GetObject("object");
        rusting.erase(id);
        if (world.Find(id)) world.Destroy(id); // a taken cog cancelled its rust, so it is still here
    }));
}

FallenCogs::~FallenCogs() {
    for (const auto &pending : rusting) manager.Cancel(pending.second);
    for (auto id : handlers) manager.Unregister(id);
}

void FallenCogs::Drop(GameObject &runner) {
    int cogs = 0;
    world.Each<Cog>([&](GameObject &, Cog &) { ++cogs; });
    if (cogs >= MAX_COGS) return;
    // Where the runner fell; a fall into a pit leaves its cog hovering at running height.
    const Vec2 at = runner.Get<Transform>()->Center();
    const float x = std::clamp(at.x, COG_SIZE / 2, LEVEL_WIDTH - COG_SIZE / 2);
    const float y = std::min(at.y, FLOOR_Y - 45);
    GameObject &cog = world.Create("cog");
    cog.Add<Transform>(x - COG_SIZE / 2, y - COG_SIZE / 2, COG_SIZE, COG_SIZE);
    cog.Add<NetIdentity>(); // the authority's, like the course
    auto &c = cog.Add<Cog>();
    c.from = OwnerOf(runner);
    rusting[cog.Id()] = manager.RaiseAfter(Event(COG_RUST).Object("object", cog.Id()), rustSeconds);
    manager.Raise(Event(COG_DROP).Object("object", cog.Id()).Object("runner", runner.Id()).Int("from", c.from)
                      .Float("x", x).Float("y", y));
}

void FallenCogs::Update() {
    std::vector<std::pair<ObjectId, ObjectId>> grabs; // cog, runner: the first to touch it
    world.Each<Transform, Cog>([&](GameObject &cog, Transform &area, Cog &) {
        ObjectId taker = NO_OBJECT;
        world.Each<Racer, Transform>([&](GameObject &runner, Racer &, Transform &body) {
            if (taker == NO_OBJECT && Racing(runner) && (!owns || owns(runner)) && body.Overlaps(area)) taker = runner.Id();
        });
        if (taker != NO_OBJECT) grabs.emplace_back(cog.Id(), taker);
    });
    for (const auto &[cog, runner] : grabs) Take(*world.Find(cog), *world.Find(runner));
}

void FallenCogs::Take(GameObject &cog, GameObject &runner) {
    const ObjectId id = cog.Id();
    // Its rust is still waiting on the Timeline: call it off.
    if (auto it = rusting.find(id); it != rusting.end()) {
        manager.Cancel(it->second);
        rusting.erase(it);
    }
    const int from = cog.Get<Cog>()->from;
    world.Destroy(id);
    if (const auto *boost = runner.Get<Boost>()) GiveBoost(runner, std::max(boost->remaining, COG_BOOST_SECONDS));
    manager.Raise(Event(COG_TAKEN).Object("object", id).Object("runner", runner.Id())
                      .Int("from", from).Int("by", OwnerOf(runner)));
}

std::string CogNews(const Event &taken, int me) {
    const int from = static_cast<int>(taken.GetInt("from", -1)), by = static_cast<int>(taken.GetInt("by", -1));
    auto name = [&](int owner) { return owner == me ? std::string("YOU") : "P" + std::to_string(owner + 1); };
    if (by == from) return by == me ? "YOU TOOK BACK YOUR OWN COG" : name(by) + " TOOK BACK THEIR OWN COG";
    return name(by) + " GRABBED " + (from == me ? std::string("YOUR") : name(from) + "'S") + " COG";
}

} // namespace clockwork
