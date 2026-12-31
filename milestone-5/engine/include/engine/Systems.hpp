#pragma once

#include "engine/Components.hpp"
#include "engine/World.hpp"

#include <SDL3/SDL.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace engine {

// Restricts a system to a subset of objects.
using ObjectFilter = std::function<bool(const GameObject &)>;

// -1 for objects without a NetIdentity.
int OwnerOf(const GameObject &object);
ObjectFilter OwnedBy(int owner);

struct PhysicsSettings {
    float gravity = 1800.0f;  // Units per second squared.
    float maxFallSpeed = 1400.0f;
    float maxStep = 1.0f / 120.0f;  // Maximum physics sub-step.
};

// A solid a body hit during a physics step, from the body's side.
struct Contact {
    enum class Side : uint8_t { Left, Right, Floor, Ceiling };
    ObjectId body;
    ObjectId other;
    Side side;
};
const char *SideName(Contact::Side side);

struct RespawnEvent {
    ObjectId object;
    ObjectId zone;
    ObjectId spawn;
};

// A mover inside a trigger collider.
struct TriggerContact {
    ObjectId trigger;
    ObjectId other;
};

// Enter and Exit fire once; Stay fires every update.
struct TriggerEvent {
    enum class Type : uint8_t { Enter, Stay, Exit };
    Type type;
    ObjectId trigger;
    ObjectId other;
};

// Turns trigger contacts into enter/stay/exit events.
class TriggerTracker {
public:
    std::vector<TriggerEvent> Update(World &world, const ObjectFilter &filter = {});
    void Clear() { inside.clear(); }

private:
    std::vector<std::pair<ObjectId, ObjectId>> inside;  // Sorted (trigger, other).
};

// Maps a key to one or more InputState buttons.
struct KeyBinding {
    SDL_Scancode key;
    uint32_t button;
};
// WASD/arrows to move, W/Up/Space to jump, E/Enter for Action.
std::vector<KeyBinding> DefaultKeyBindings();

namespace systems {

// Positions every PathMover for the given time.
void MovePaths(World &world, double seconds);

// Converts input into velocity for platformer controllers.
void ApplyControllers(World &world, const ObjectFilter &filter = {});

// Applies gravity and resolves movement per axis against solids, carrying riders on moving platforms.
void StepPhysics(World &world, float dt, const PhysicsSettings &settings = {}, const ObjectFilter &filter = {},
                 std::vector<Contact> *contacts = nullptr);

// Sends Respawn objects overlapping a DeathZone back to their spawn point.
std::vector<RespawnEvent> ApplyDeathZones(World &world, const ObjectFilter &filter = {});

// All movers currently inside trigger colliders.
std::vector<TriggerContact> FindTriggerContacts(World &world, const ObjectFilter &filter = {});

// Fills InputState from the keyboard; `isDown` overrides it.
void ReadKeyboard(InputState &input, const std::vector<KeyBinding> &bindings = DefaultKeyBindings(),
                  const std::function<bool(SDL_Scancode)> &isDown = {});

// Spawn point with this index, else the lowest-indexed one.
GameObject *FindSpawn(World &world, int index);
// Places the object bottom-centred on the spawn point and stops it.
bool PlaceAtSpawn(World &world, GameObject &object, int index);

// Scrolls cameras when targets push into boundaries, then clamps to bounds.
void UpdateCameras(World &world);

// Creates the scroll boundaries for a camera.
int AddScrollBoundaries(World &world, ObjectId camera, float insetX, float insetY = 0.0f);

} // namespace systems

// Loads and caches sprites from the media folder.
class TextureCache {
public:
    SDL_Texture *Get(SDL_Renderer *renderer, const std::string &name);
    void SetRoot(const std::string &directory) { root = directory; }
    // Registers a game-created texture under a sprite name.
    void Put(const std::string &name, SDL_Texture *texture) { cache[name] = texture; }

private:
    std::map<std::string, SDL_Texture *> cache;  // Failed loads cached as nullptr.
    std::string root;
};

namespace systems {

// Draws visible Renderables by layer; `seconds` drives animation.
void Render(const World &world, SDL_Renderer *renderer, const Camera &camera, float scale,
            double seconds, TextureCache *textures = nullptr);

} // namespace systems

} // namespace engine
