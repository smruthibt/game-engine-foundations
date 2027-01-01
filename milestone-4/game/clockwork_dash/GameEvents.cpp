#include "GameEvents.hpp"
#include "FallenCogs.hpp"

#include <cmath>

namespace clockwork {
using namespace engine;

namespace {
// What a collision means in the race. Anything else - landing on a floor, running into
// a wall - is physics' business alone.
enum class Meeting { None, Hazard, Stomp, Bump };
Meeting Classify(const GameObject &other, const std::string &side) {
    if (other.Has<Hazard>()) return Meeting::Hazard;
    if (side == "floor" && other.Has<Racer>()) return Meeting::Stomp;
    if (side == "ceiling" && other.Has<Impact>()) return Meeting::Bump;
    return Meeting::None;
}
const char *MeetingName(Meeting meeting) {
    switch (meeting) {
    case Meeting::Hazard: return "hazard";
    case Meeting::Stomp: return "stomp";
    case Meeting::Bump: return "bump";
    case Meeting::None: break;
    }
    return "";
}
// Down with a direction, on either side of the keyboard.
const std::vector<std::vector<SDL_Scancode>> DASH_KEYS = {
    {SDL_SCANCODE_S, SDL_SCANCODE_A}, {SDL_SCANCODE_S, SDL_SCANCODE_D},
    {SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT}, {SDL_SCANCODE_DOWN, SDL_SCANCODE_RIGHT}};
bool InDashChord(SDL_Scancode key) {
    for (const auto &chord : DASH_KEYS)
        for (SDL_Scancode k : chord) if (k == key) return true;
    return false;
}
} // namespace

std::string MeetingOf(const GameObject &other, const std::string &side) { return MeetingName(Classify(other, side)); }

std::vector<EventType> ClientRequestEvents() { return {RESTART_REQUEST}; }
std::vector<EventType> ServerBroadcastEvents() { return {RACE_NOTICE}; }
bool FromServer(const Event &e) { return e.remote && e.source == SOURCE_LOCAL; }

ServerRaceNetwork::ServerRaceNetwork(SceneServer &scene, EventManager &m) : manager(m) {
    // Only restart requests may enter the authoritative gameplay event manager.
    scene.ShareEvents(manager, ServerBroadcastEvents());
    scene.AllowClientEvents(ClientRequestEvents(), [](const World &world, int owner, const Event &e) {
        const auto field = e.Params().find("object");
        if (e.Params().size() != 1 || field == e.Params().end() ||
            field->second.GetKind() != Value::Kind::Object || e.delay != 0) return false;
        const auto *runner = world.Find(field->second.AsObject());
        return runner && runner->Has<Racer>() && OwnerOf(*runner) == owner;
    });
    handlers.push_back(manager.Register(RESTART_REQUEST, [this, &scene](const Event &e) {
        if (!e.remote || e.source < 0) return;
        auto &world = scene.GetWorld();
        auto *runner = Player(world, e.source); // source is assigned by the server socket
        if (!runner || runner->Id() != e.GetObject("object") || runner->Get<Racer>()->down) return;
        Restart(world, *runner);
        manager.Raise(Event(RACE_NOTICE).Text("kind", "restart").Object("object", runner->Id()));
    }));
    handlers.push_back(manager.Register(std::vector<EventType>{events::COLLISION, events::DEATH, events::SPAWN},
        [this, &scene](const Event &e) {
            if (e.remote) return;
            std::string meeting;
            if (e.Is(events::COLLISION)) {
                // Only a meeting that changes the race is news to the clients.
                const GameObject *other = scene.GetWorld().Find(e.GetObject("b"));
                if (other) meeting = MeetingName(Classify(*other, e.GetText("side")));
                if (meeting.empty()) return;
            }
            manager.Raise(Event(RACE_NOTICE).Text("kind", e.Type().Name())
                .Object("object", e.GetObject("object", e.GetObject("a")))
                .Object("other", e.GetObject("b", e.GetObject("zone")))
                .Text("side", e.GetText("side")).Text("cause", e.GetText("cause"))
                .Text("meeting", meeting) // collisions: "hazard", "stomp" or "bump"
                .Int("spawn", e.GetInt("spawn")));
        }));
    // Fallen cogs (FallenCogs.hpp): the clients see each cog in the snapshots; these
    // notices say what happened to it, and who dropped and took it.
    handlers.push_back(manager.Register(std::vector<EventType>{COG_DROP, COG_TAKEN, COG_RUST}, [this](const Event &e) {
        if (e.remote) return;
        manager.Raise(Event(RACE_NOTICE).Text("kind", e.Type().Name())
            .Object("object", e.GetObject("object")).Object("other", e.GetObject("runner"))
            .Int("from", e.GetInt("from", -1)).Int("by", e.GetInt("by", -1)));
    }));
}
ServerRaceNetwork::~ServerRaceNetwork() {
    for (auto id : handlers) manager.Unregister(id);
}

std::vector<KeyBinding> KeyBindings() {
    std::vector<KeyBinding> bindings = DefaultKeyBindings();
    bindings.push_back({SDL_SCANCODE_R, RESTART});
    for (SDL_Scancode key : {SDL_SCANCODE_P, SDL_SCANCODE_O, SDL_SCANCODE_L, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3})
        bindings.push_back({key, 0}); // replay keys: input events, but no button on the runner
    return bindings;
}

LocalInput::LocalInput(EventManager &m, std::vector<KeyBinding> bindings)
    : manager(m), keys(m, std::move(bindings)), chords(m, DASH_CHORD_SECONDS) {
    for (const auto &chord : DASH_KEYS) chords.Add(DASH_CHORD, chord);
    handler = manager.Register(events::INPUT, [this](const Event &e) {
        if (e.remote) return;   // this window's keys only
        InputEvents::Apply(e, intent);
        // Letting go of a key in the chord releases DASH, so the next press can dash again.
        if (!e.GetBool("down") && InDashChord(static_cast<SDL_Scancode>(e.GetInt("key")))) dashing = false;
    });
    // The chord is raised while its last key's input event is handled, so it arrives on
    // the next Handle(): one frame after the keys, like any event a handler raises.
    chordHandler = manager.Register(events::CHORD, [this](const Event &e) {
        if (!e.remote && e.GetText("name") == DASH_CHORD) dashing = true;
    });
}

LocalInput::~LocalInput() {
    manager.Unregister(handler);
    manager.Unregister(chordHandler);
}

size_t LocalInput::Poll(ObjectId runner, const std::function<bool(SDL_Scancode)> &isDown) {
    return keys.Update(runner, isDown);
}

void LocalInput::Apply(GameObject &runner) const {
    if (auto *state = runner.Get<InputState>()) state->buttons = Buttons();
}

// --- collisions, deaths and spawns ---------------------------------------------------

RaceEvents::RaceEvents(EventManager &m, World &w, ObjectFilter filter, double respawnSeconds)
    : manager(m), world(w), owns(std::move(filter)), collisions(m),
      respawns(m, w, owns, respawnSeconds) {
    handlers.push_back(manager.Register(events::COLLISION, [this](const Event &e) { OnCollision(e); }));
    // After RespawnEvents' own handlers: it has counted the death and raised the spawn,
    // or stood the runner on its spawn point.
    handlers.push_back(manager.Register(events::DEATH, [this](const Event &e) {
        GameObject *runner = world.Find(e.GetObject("object"));
        if (!runner || !runner->Has<Racer>() || !Owns(*runner)) return;
        doomed.erase(runner->Id());
        KnockOut(*runner);
    }));
    handlers.push_back(manager.Register(events::SPAWN, [this](const Event &e) {
        GameObject *runner = world.Find(e.GetObject("object"));
        if (!runner || !runner->Has<Racer>() || !Owns(*runner)) return;
        Revive(*runner);
    }));
}

RaceEvents::~RaceEvents() {
    for (EventManager::HandlerId id : handlers) manager.Unregister(id);
}

void RaceEvents::FindPits(const ObjectFilter &filter) {
    // A runner whose hazard death is on its way is not also killed by the pit.
    respawns.Update([&](const GameObject &o) { return (!filter || filter(o)) && !doomed.count(o.Id()); });
}

void RaceEvents::Touch(GameObject &runner, GameObject &other, Contact::Side side) {
    contacts.push_back(Contact{runner.Id(), other.Id(), side});
}

void RaceEvents::Touch(GameObject &runner, GameObject &hazard) {
    const Vec2 a = runner.Get<Transform>()->Center(), b = hazard.Get<Transform>()->Center();
    const float dx = b.x - a.x, dy = b.y - a.y;
    const Contact::Side side = std::abs(dx) >= std::abs(dy) ? (dx > 0 ? Contact::Side::Right : Contact::Side::Left)
                                                            : (dy > 0 ? Contact::Side::Floor : Contact::Side::Ceiling);
    Touch(runner, hazard, side);
}

void RaceEvents::EndStep() {
    collisions.Update(contacts);
    contacts.clear();
    manager.Handle();
}

void RaceEvents::OnCollision(const Event &e) {
    GameObject *runner = world.Find(e.GetObject("a"));
    GameObject *other = world.Find(e.GetObject("b"));
    if (!runner || !other || !runner->Has<Racer>() || runner->Get<Racer>()->down || !Owns(*runner)) return;
    switch (Classify(*other, e.GetText("side"))) {
    case Meeting::Hazard: Kill(*runner, *other); break;
    case Meeting::Stomp: StompRunner(*runner, *other); break;
    case Meeting::Bump: BumpLedge(*runner, *other); break;
    case Meeting::None: break;
    }
}

void RaceEvents::Kill(GameObject &runner, const GameObject &hazard) {
    const ObjectId id = runner.Id();
    if (respawns.Dying(id) || !doomed.insert(id).second) return; // its death is already on its way
    manager.Raise(Event(events::DEATH, PRIORITY_HIGH)
                      .Object("object", id)
                      .Object("zone", hazard.Id())
                      .Text("cause", hazard.Kind())); // "saw" or "electric"
}

} // namespace clockwork
