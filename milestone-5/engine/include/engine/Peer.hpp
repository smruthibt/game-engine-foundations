#pragma once

#include "engine/Network.hpp"
#include "engine/Timeline.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace engine {

// Peer-to-peer mesh: each peer binds portBase + id and subscribes to all others; offers a shared clock and event log.
class Peer {
public:
    struct Config {
        int portBase = 0;
        int maxPeers = 4;
        int gossipMs = 250;
        std::vector<std::string> topics;  // Game topics to subscribe to.
    };

    explicit Peer(Config config);

    // Binds a slot to claim an id; negative takes the first free one. Returns -1 on failure.
    int Claim(int requested = -1);
    void ConnectAll();

    int Id() const { return id; }
    int MaxPeers() const { return config.maxPeers; }
    const std::string &LastError() const { return lastError; }

    // Shared clock: peers agree on the earliest proposed epoch.
    void EnableSharedClock();
    Timeline &SharedClock() { return sharedClock; }
    double SharedSeconds();
    int64_t Epoch() const;
    int EpochProposer() const;
    int EpochAdoptions() const;
    bool HeardFrom(int peerId) const;  // Any epoch received from this peer.
    bool AgreesOnEpoch(int peerId) const;  // Peer's last epoch matches ours.

    // Replicated event log entry, deduplicated by (owner, seq).
    struct Event {
        int owner = -1;
        int64_t seq = 0;
        std::string payload;
    };
    // Thread-safe; sent on the next gossip.
    void AppendEvent(const std::string &payload);

    // Start time in microseconds, so a reused slot never repeats sequence numbers.
    int64_t FirstSeq() const { return firstSeq; }
    // True once after new events arrive.
    bool TakeEventsDirty();
    std::vector<Event> Events() const;
    size_t EventCount() const;

    // Worker thread; sent to every peer immediately.
    void Publish(const std::string &topic, const std::string &payload);

    // Worker thread: drains messages and gossips epoch and events every period.
    void Tick(const std::function<void(const std::string &topic, std::istringstream &body, int fromId)> &onMessage,
              const std::function<std::string()> &epochExtras = nullptr,
              const std::function<std::vector<std::string>()> &extraGossip = nullptr);

    int MessagesHeard() const { return messagesHeard; }

private:
    void OnEpoch(std::istringstream &in, const std::function<void(const std::string &, std::istringstream &, int)> &onMessage);
    void OnEvents(std::istringstream &in);
    std::vector<std::string> EncodeKnownEvents() const;

    Config config;
    int id = -1;
    std::string lastError;

    net::Socket pub{net::SocketType::Publish};
    net::Socket sub{net::SocketType::Subscribe};

    // Guards state shared between main and worker threads.
    mutable std::mutex mutex;

    bool clockEnabled = false;
    Timeline sharedClock{nullptr, 1};
    int64_t epoch = 0;
    int epochProposer = -1;
    int epochAdoptions = 0;
    std::vector<int64_t> peerEpoch;
    std::vector<bool> peerHeard;

    std::vector<Event> events;
    std::set<std::pair<int, int64_t>> eventIds;
    const int64_t firstSeq = Timeline::RealTimeNow();
    int64_t nextSeq = firstSeq;
    bool eventsDirty = false;

    long long lastGossipMs = 0;
    std::atomic<int> messagesHeard{0};
};

} // namespace engine
