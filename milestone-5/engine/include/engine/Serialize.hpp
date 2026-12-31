#pragma once

#include "engine/GameObject.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace engine {

// Text uses round-trippable tokens; Binary uses little-endian fixed-width fields.
enum class Encoding : uint8_t { Text, Binary };

const char *EncodingName(Encoding encoding);
bool ParseEncoding(const std::string &name, Encoding &out);

struct ComponentInfo;

// Encoding-agnostic field writer used by components.
class Writer {
public:
    virtual ~Writer() = default;
    virtual void U8(uint8_t v) = 0;
    virtual void U16(uint16_t v) = 0;
    virtual void U32(uint32_t v) = 0;
    virtual void I32(int32_t v) = 0;
    virtual void I64(int64_t v) = 0;
    virtual void F32(float v) = 0;
    virtual void Str(const std::string &v) = 0;
    void Bool(bool v) { U8(v ? 1 : 0); }

    // Writes a component type: name in text, 16-bit wire id in binary.
    virtual void Tag(const ComponentInfo &info) = 0;

    // Appends output from another writer of the same encoding.
    virtual void Raw(const std::string &encoded) = 0;

    virtual const std::string &Data() const = 0;
    virtual std::string Take() = 0;
    virtual void Clear() = 0;
};

// Field reader; marks itself failed on malformed input instead of throwing.
class Reader {
public:
    virtual ~Reader() = default;
    virtual uint8_t U8() = 0;
    virtual uint16_t U16() = 0;
    virtual uint32_t U32() = 0;
    virtual int32_t I32() = 0;
    virtual int64_t I64() = 0;
    virtual float F32() = 0;
    virtual std::string Str() = 0;
    bool Bool() { return U8() != 0; }

    // Returns nullptr and fails for unregistered types.
    virtual const ComponentInfo *Tag() = 0;

    bool Ok() const { return ok; }
    void Fail() { ok = false; }
    virtual bool AtEnd() const = 0;

protected:
    bool ok = true;
};

std::unique_ptr<Writer> MakeWriter(Encoding encoding);
// `data` must outlive the reader.
std::unique_ptr<Reader> MakeReader(Encoding encoding, const std::string &data, size_t start = 0);

// Registered component type; register identically on every endpoint before networking starts.
struct ComponentInfo {
    const char *name;
    uint16_t wireId;  // Hash of the name, stable across processes.
    ComponentKey key;
    std::unique_ptr<Component> (*make)();
};

class ComponentRegistry {
public:
    template <class T>
    static void Register() {
        Add(T::TYPE, KeyOf<T>(), []() -> std::unique_ptr<Component> { return std::make_unique<T>(); });
    }
    // Registers the engine's own components; idempotent.
    static void RegisterBuiltins();

    static const ComponentInfo *ByName(const std::string &name);
    static const ComponentInfo *ByName(const char *name, size_t length);
    static const ComponentInfo *ByWireId(uint16_t wireId);
    static const ComponentInfo *ByKey(ComponentKey key);

private:
    static void Add(const char *name, ComponentKey key, std::unique_ptr<Component> (*make)());
};

} // namespace engine
