#pragma once

#include "engine/Client.hpp"
#include "engine/EventManager.hpp"
#include "engine/Peer.hpp"
#include "engine/Server.hpp"
#include "engine/Snapshot.hpp"
#include "engine/Systems.hpp"
#include "engine/World.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace engine {

class Engine;

// Networking options shared by every endpoint and set from command-line flags.
enum class Topology : uint8_t { ClientServer, PeerToPeer };
enum class Upstream : uint8_t { State, Input };

struct NetOptions {
    Topology topology = Topology::ClientServer;
    Encoding encoding = Encoding::Text;
    bool delta = false;
    Upstream upstream = Upstream::State;
    int keyframeEvery = 60;

    // Parses --topology, --encoding, --delta, --upstream and --keyframe.
    static bool Parse(int argc, char **argv, NetOptions &out, std::string *error = nullptr);
    std::string Describe() const;

    SnapshotOptions Downstream() const;  // Authority to endpoints.
    SnapshotOptions Upward() const;  // Endpoint to authority.
};

struct LatencySummary {
    size_t samples = 0;
    double meanMs = 0, p50Ms = 0, p95Ms = 0, maxMs = 0;
};

// Thread-safe network counters for HUDs and benchmarks.
class NetStats {
public:
    std::atomic<uint64_t> messagesOut{0}, messagesIn{0};
    std::atomic<uint64_t> bytesOut{0}, bytesIn{0};
    std::atomic<uint64_t> encodeMicros{0}, decodeMicros{0};
    std::atomic<uint64_t> decoded{0};
    std::atomic<uint64_t> skipped{0};
    std::atomic<uint64_t> eventPolls{0};
    std::atomic<uint64_t> eventsRejected{0}, eventRetries{0}, eventGaps{0};
    std::atomic<uint64_t> eventsOut{0}, eventsIn{0};

    // One-way latency from owner stamp to remote apply.
    void AddLatency(int64_t micros);
    LatencySummary Latency() const;
    void ResetLatency();

private:
    mutable std::mutex mutex;
    std::vector<int64_t> samples;
    size_t next = 0;
    static constexpr size_t MAX = 4096;
};

// Authoritative server holding the World; replicates it to clients and relays shared events.
class SceneServer {
public:
    struct Callbacks {
        // Create the joining client's player.
        std::function<void(World &, int clientId)> onJoin;
        // Called before the client's objects are destroyed.
        std::function<void(World &, int clientId)> onLeave;
        std::function<void(World &, float dt)> step;
        std::function<std::string(World &, int clientId, const std::string &request)> onRequest;
    };

    SceneServer(Engine &engine, Server::Config config, NetOptions options);

    // Blocks until stopped; callbacks run with the world mutex held.
    bool Run(const Callbacks &callbacks);
    void Stop() { server.Stop(); }

    World &GetWorld() { return world; }
    Server &GetServer() { return server; }
    const NetStats &Stats() const { return stats; }
    const NetOptions &Options() const { return options; }
    const SnapshotStats &LastSnapshot() const { return lastSnapshot; }

    // Objects this server simulates.
    ObjectFilter Authority() const;

    // Excludes objects from the broadcast world.
    void SetRelayFilter(ObjectFilter filter);

    // Before Run(): forwards these event types reliably to every client.
    void ShareEvents(EventManager &manager, const std::vector<EventType> &types);
    // Before Run(): client events are denied unless allowed; the validator runs under the world mutex.
    using EventValidator = std::function<bool(const World &, int, const Event &)>;
    void AllowClientEvents(const std::vector<EventType> &types, EventValidator validator = {});

private:
    void ApplyInbox();
    std::string EventRequest(int clientId, const std::string &request);

    Engine &engine;
    Server server;
    NetOptions options;
    World world;
    SnapshotEncoder downstream;
    SnapshotDecoder upstream;
    std::mutex inboxMutex;
    // Client messages queued by network threads, applied at step start.
    std::vector<std::pair<int, std::string>> inbox, applying;
    uint32_t tick = 0;
    SnapshotStats lastSnapshot;
    NetStats stats;

    // Guards the event state below.
    std::mutex eventMutex;
    EventManager *events = nullptr;
    std::set<uint32_t> shared;
    struct EventStream {
        std::deque<Event> pending;
        uint64_t first = 1, offered = 0, received = 0, rejected = 0;
        bool gap = false;
    };
    std::map<int, EventStream> eventStreams;
    std::set<std::string> acceptedTypes;
    EventValidator eventValidator;

    ObjectFilter relay;  // Guarded by the world mutex.
};

// Client-side replica of the server World plus locally owned objects.
class SceneClient {
public:
    SceneClient(Client::Config config, NetOptions options);

    // Main thread, before the loop.
    bool Join();
    const std::string &LastError() const { return client.LastError(); }
    void Leave() { client.Leave(); }

    int Id() const { return client.Id(); }
    World &GetWorld() { return world; }
    // This client's player once received; world must be locked.
    GameObject *MyPlayer();
    ObjectFilter Authority() const;

    // Marks owned objects as sampled now, for latency measurement.
    void StampLocal();

    // Call from the engine's worker thread every iteration.
    void Tick(float dt, std::mutex &worldMutex);

    // Sends these types to the server with acknowledgement; received ones are queued on manager.
    void ShareEvents(EventManager &manager, const std::vector<EventType> &types);

    // False after a retention overflow; reconnect to recover.
    bool EventStreamHealthy() const;
    std::string LastEventError() const;

    bool HasWorld() const { return hasWorld; }
    Client &GetClient() { return client; }
    const NetStats &Stats() const { return stats; }

private:
    void MeasureLatency();
    void TickEvents();

    Client client;
    NetOptions options;
    World world{1u << 30};  // Local ids start high to avoid server ids.
    SnapshotEncoder up;
    SnapshotDecoder down;
    uint32_t tick = 0;
    std::atomic<bool> hasWorld{false};
    std::map<ObjectId, int64_t> lastStamp;
    int64_t lastSentStamp = 0;
    std::vector<std::string> inbox;
    bool ticked = false;
    NetStats stats, discard;

    mutable std::mutex eventMutex;
    EventManager *events = nullptr;
    std::set<uint32_t> shared;
    std::vector<Event> eventOut;
    std::vector<Event> sending;
    uint64_t sendFirst = 1, receivedUntil = 0;
    std::deque<std::pair<double, Event>> scheduled;
    double serverSample = 0, serverRate = 0;
    int64_t sampleWall = 0, nextEventPoll = 0;  // Wall time; polls capped at 30 Hz.
    bool eventFailed = false;
    std::string eventError;
};

// Serverless peer: owns its objects and simulates shared ones from a common clock.
class ScenePeer {
public:
    struct Config {
        Peer::Config peer;
        float sendIntervalSeconds = 1.0f / 60.0f;
        int heartbeatMs = 500;
        int peerTimeoutMs = 3000;
    };

    ScenePeer(Config config, NetOptions options);
    ~ScenePeer();

    // Build the shared level first; afterwards new ids come from this peer's range.
    int Claim(int requested = -1);
    const std::string &LastError() const { return peer.LastError(); }

    int Id() const { return peer.Id(); }
    World &GetWorld() { return world; }
    Peer &GetPeer() { return peer; }
    ObjectFilter Authority() const;
    void StampLocal();

    void Tick(float dt, std::mutex &worldMutex);

    // Handles these types locally and publishes them to other peers.
    void ShareEvents(EventManager &manager, const std::vector<EventType> &types);

    int PeersHeard() const;
    const NetStats &Stats() const { return stats; }

private:
    void Send(std::mutex &worldMutex, bool fullState);
    void OnSnapshot(int sender, const std::string &snapshot, std::mutex &worldMutex);

    Config config;
    NetOptions options;
    Peer peer;
    World world;
    SnapshotEncoder up;
    SnapshotEncoder state;  // Always full state: heartbeats and corrections.
    SnapshotDecoder down;
    uint32_t tick = 0;
    float sendAccumulator = 0.0f;
    int sendsSinceState = 0;
    long long lastSendMs = 0;
    std::map<int, long long> lastHeardMs;
    std::map<ObjectId, int64_t> lastStamp;
    int64_t lastSentStamp = 0;
    mutable std::mutex heardMutex;
    NetStats stats;

    std::mutex eventMutex;
    EventManager *events = nullptr;
    std::set<uint32_t> shared;
    std::vector<Event> eventOut;  // Handled locally, not yet published.
};

} // namespace engine
