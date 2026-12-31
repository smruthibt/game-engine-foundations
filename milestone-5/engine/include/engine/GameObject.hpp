#pragma once

#include "engine/Memory.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace engine {

class Writer;
class Reader;
class GameObject;

using ObjectId = uint32_t;
// Reserved id meaning "no object".
constexpr ObjectId NO_OBJECT = 0;

// Per-type component identity without RTTI.
using ComponentKey = const void *;
template <class T>
ComponentKey KeyOf() {
    static const char key = 0;
    return &key;
}

// Base for all components: plain data with optional network serialization.
class Component {
public:
    virtual ~Component() = default;

    // Network name, or nullptr for local-only components.
    virtual const char *TypeName() const { return nullptr; }

    // Read must consume exactly what Write produces.
    virtual void Write(Writer &) const {}
    virtual void Read(Reader &) {}

    GameObject &Owner() const { return *owner; }

private:
    friend class GameObject;
    GameObject *owner = nullptr;
};

// Declares a component's network name and routes allocation through its TypePool.
#define ENGINE_COMPONENT(Name)                                                                  \
    static constexpr const char *TYPE = #Name;                                                  \
    const char *TypeName() const override { return TYPE; }                                      \
    static void *operator new(std::size_t bytes) { return ::engine::TypePool<Name>::Instance().Allocate(bytes); } \
    static void operator delete(void *p) { ::engine::TypePool<Name>::Instance().Free(p); }

// An id, a kind, a name and a set of components; behaviour lives in systems.
class GameObject {
public:
    explicit GameObject(ObjectId id, std::string kind = {}, std::string name = {});
    GameObject(const GameObject &) = delete;
    GameObject &operator=(const GameObject &) = delete;

    ObjectId Id() const { return id; }

    // Game-defined category, replicated with the object.
    const std::string &Kind() const { return kind; }
    void SetKind(std::string k) { kind = std::move(k); }

    // Local label for logs and lookups; not replicated.
    const std::string &Name() const { return name; }
    void SetName(std::string n) { name = std::move(n); }

    template <class T, class... Args>
    T &Add(Args &&...args) {  // Adds a component, replacing any existing one of the same type.
        auto component = std::make_unique<T>(std::forward<Args>(args)...);
        T &ref = *component;
        Attach(KeyOf<T>(), std::move(component));
        return ref;
    }

    template <class T>
    T *Get() {
        return static_cast<T *>(Find(KeyOf<T>()));
    }
    template <class T>
    const T *Get() const {
        return static_cast<const T *>(Find(KeyOf<T>()));
    }
    template <class T>
    bool Has() const {
        return Find(KeyOf<T>()) != nullptr;
    }
    template <class T>
    bool Remove() {
        return Detach(KeyOf<T>());
    }

    // Untyped access for code that only knows the component key.
    void Attach(ComponentKey key, std::unique_ptr<Component> component);
    Component *Find(ComponentKey key) const;
    bool Detach(ComponentKey key);

    struct Slot {
        ComponentKey key;
        std::unique_ptr<Component> component;
        bool replicated = false;  // Set by snapshots; only replicated components can be removed by the network.
    };
    const std::vector<Slot> &Components() const { return components; }
    void MarkReplicated(ComponentKey key, bool replicated = true);
    bool IsReplicated(ComponentKey key) const;

    // True between World::Destroy() and the next Flush().
    bool IsDestroyed() const { return destroyed; }

private:
    friend class World;

    ObjectId id;
    std::string kind;
    std::string name;
    std::vector<Slot> components;
    bool destroyed = false;
};

} // namespace engine
