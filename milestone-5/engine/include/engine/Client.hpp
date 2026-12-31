#pragma once

#include "engine/Network.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace engine {

// Client networking: join, request/reply channel, world subscription and paced state upload.
class Client {
public:
    struct Config {
        int joinPort = 0;
        int worldPort = 0;
        const char *worldTopic = "WORLD";
        float sendIntervalSeconds = 1.0f / 60.0f;  // Game time between sends.
        int timeoutMs = 2000;
        int heartbeatMs = 1000;  // Sends a PING after this much idle wall time; 0 disables.
        std::string host = "localhost";  // Server hostname or IPv4 address.
        int worldQueue = 32;  // Queued world messages before dropping.
    };

    explicit Client(Config config);
    ~Client();

    // Main thread, before the loop; false if the server did not answer.
    bool Join();

    // Idempotent; called by the destructor.
    void Leave();

    int Id() const { return id; }
    int ChannelPort() const { return channelPort; }
    int MaxClients() const { return maxClients; }
    const std::string &LastError() const { return lastError; }

    // Synchronous request on this client's channel; false on timeout.
    bool Request(const std::string &request, std::string &reply);

    // Drains world messages and sends state when enough game time has passed.
    bool Tick(float dt,
              const std::function<void(const std::string &world)> &onWorld,
              const std::function<std::string()> &encodeState);

    // True while the server is replying or broadcasting.
    bool Connected() const { return connected; }
    int RoundTrips() const { return roundTrips; }
    int SendsPerSecond() const { return sendsPerSecond; }
    // Server timed this client out; rejoin to continue.
    bool Dropped() const { return dropped; }
    int Heartbeats() const { return heartbeats; }

private:
    // Adds the session id and detects GONE replies.
    bool Exchange(const std::string &payload, std::string &reply);

    Config config;
    int id = -1;
    uint64_t session = 0;
    int channelPort = 0;
    int maxClients = 0;
    bool left = false;
    std::string lastError;

    net::Socket channel{net::SocketType::Request};
    net::Socket world{net::SocketType::Subscribe};

    float sendAccumulator = 0.0f;
    int sendsThisWindow = 0;
    long long windowStartMs = 0;
    long long lastExchangeMs = 0;

    std::atomic<bool> connected{false};
    std::atomic<int> roundTrips{0};
    std::atomic<int> sendsPerSecond{0};
    std::atomic<bool> dropped{false};
    std::atomic<int> heartbeats{0};
};

} // namespace engine
