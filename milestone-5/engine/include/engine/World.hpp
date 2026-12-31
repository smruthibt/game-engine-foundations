#pragma once

#include "engine/GameObject.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace engine {

// Owns every GameObject in a scene; destruction is deferred until Flush().
class World {
public:
    explicit World(ObjectId firstId = 1);
    // Non-copyable: object deleters reference this World's allocator.
    World(const World &) = delete;
    World &operator=(const World &) = delete;

    // Pools storage for GameObjects; returns false while pooled objects are alive. 0 reverts to the heap.
    bool ReserveObjects(size_t capacity, bool overflowToHeap = true);
    const ObjectAllocator<GameObject> &Objects() const { return allocator; }

    GameObject &Create(const std::string &kind = {}, const std::string &name = {});
    // Returns nullptr instead of throwing when a non-overflowing pool is full.
    GameObject *TryCreate(const std::string &kind = {}, const std::string &name = {});

    // Creates (or revives) an object with an id assigned by the authority.
    GameObject &CreateWithId(ObjectId id, const std::string &kind = {});

    GameObject *Find(ObjectId id);
    const GameObject *Find(ObjectId id) const;
    GameObject *FindByName(const std::string &name);

    void Destroy(ObjectId id);
    size_t DestroyIf(const std::function<bool(const GameObject &)> &predicate);

    // Deletes objects destroyed since the last Flush; returns the count.
    size_t Flush();

    size_t Count() const;
    std::vector<ObjectId> Ids() const;

    // Visits every live object holding all of Ts, in id order.
    template <class... Ts, class F>
    void Each(F &&fn) {
        for (auto &entry : objects) {
            GameObject &object = *entry.second;
            if (object.destroyed) continue;
            if ((object.template Has<Ts>() && ...)) fn(object, *object.template Get<Ts>()...);
        }
    }
    template <class... Ts, class F>
    void Each(F &&fn) const {
        for (const auto &entry : objects) {
            const GameObject &object = *entry.second;
            if (object.destroyed) continue;
            if ((object.template Has<Ts>() && ...)) fn(object, *object.template Get<Ts>()...);
        }
    }

    void Clear();

    ObjectId NextId() const { return nextId; }
    // Moves the id counter, e.g. into a peer's own id range.
    void SetNextId(ObjectId id) { nextId = id == NO_OBJECT ? 1 : id; }

private:
    GameObject *Insert(ObjectId id, const std::string &kind, const std::string &name);

    ObjectAllocator<GameObject> allocator;
    std::map<ObjectId, ObjectAllocator<GameObject>::Ptr> objects;
    std::vector<ObjectId> pending;
    ObjectId nextId;
};

} // namespace engine
