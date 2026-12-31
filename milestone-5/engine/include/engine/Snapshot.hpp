#pragma once

#include "engine/Serialize.hpp"
#include "engine/Systems.hpp"
#include "engine/World.hpp"

#include <climits>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace engine {

// Encoding, delta mode and component whitelist for snapshots.
struct SnapshotOptions {
    Encoding encoding = Encoding::Text;
    bool delta = false;
    int keyframeEvery = 60;
    std::vector<std::string> components;

    SnapshotOptions() = default;
    SnapshotOptions(Encoding e, bool deltaStream = false, int keyframe = 60, std::vector<std::string> only = {})
        : encoding(e), delta(deltaStream), keyframeEvery(keyframe), components(std::move(only)) {}
};

struct SnapshotStats {
    size_t objects = 0;
    size_t removed = 0;
    size_t bytes = 0;
    bool keyframe = false;
};

// Encodes networked objects as full or delta snapshots.
class SnapshotEncoder {
public:
    explicit SnapshotEncoder(SnapshotOptions options = {});

    // Encodes every NetIdentity object accepted by `include`.
    std::string Encode(const World &world, uint32_t tick, const ObjectFilter &include = {});

    // Makes the next Encode a full snapshot.
    void ForceKeyframe() { forceKeyframe = true; }

    const SnapshotStats &LastStats() const { return stats; }
    const SnapshotOptions &Options() const { return options; }

private:
    const ComponentInfo *Travels(ComponentKey key) const;
    void ResolveWhitelist();

    SnapshotOptions options;
    std::vector<const ComponentInfo *> allowed;
    bool resolved = false;
    std::unordered_map<ObjectId, std::string> lastSent;  // Per-object state as last sent, for deltas.
    int sinceKeyframe = 0;
    bool forceKeyframe = true;
    SnapshotStats stats;
    std::unique_ptr<Writer> body, objects, scratch;
    std::vector<std::pair<const ComponentInfo *, const Component *>> travelling;
};

// Checks the header for a full snapshot.
bool IsKeyframe(const std::string &message);

constexpr int ANY_OWNER = INT_MIN;

// Controls which incoming objects a snapshot may create or update.
struct ApplyOptions {
    int source = -1;  // Sender id: -1 server, otherwise client or peer.
    int skipOwner = ANY_OWNER;  // Ignore incoming state for objects this owner already has.
    int onlyOwner = ANY_OWNER;  // Accept only objects with this owner.
    bool createMissing = true;  // Create objects not present locally.
};

struct ApplyResult {
    bool ok = false;
    bool skipped = false;  // Delta received before any keyframe.
    bool keyframe = false;
    uint32_t tick = 0;
    int64_t sentMicros = 0;
    size_t created = 0, updated = 0, removed = 0;
    std::vector<ObjectId> createdIds;
};

// Applies snapshots to a World, tracking objects per source.
class SnapshotDecoder {
public:
    SnapshotDecoder();

    // Removals are deferred until world.Flush().
    ApplyResult Apply(World &world, const std::string &message, const ApplyOptions &options = {});

    // Drops state for a disconnected source.
    void ForgetSource(int source);

private:
    std::map<int, std::vector<ObjectId>> known;
    std::set<int> keyed;
};

} // namespace engine
