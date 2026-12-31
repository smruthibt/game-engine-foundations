#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace engine {

class Engine;

// Headless server: a join thread, one REQ/REP thread per client slot and a world publisher.
class Server {
public:
    struct Config {
        int joinPort = 0;
        int worldPort = 0;
        int clientPortBase = 0;
        int maxClients = 4;  // 0 means no limit.
        int publishHz = 60;
        int tickHz = 60;  // <= 0 runs uncapped.
        int socketTimeoutMs = 500;
        int clientTimeoutMs = 3000;  // Silence treated as a disconnect; 0 disables.
        int worldQueue = 32;  // Queued world messages per client before dropping.
        // 0 publishes on its own thread; K > 0 publishes from the main loop every K steps.
        int publishEverySteps = 0;
        const char *logTag = "server";
    };

    struct Hooks {
        // Join thread: initialize the client's player.
        std::function<void(int id)> onJoin;

        // Client thread: remove the client's player.
        std::function<void(int id)> onLeave;

        // Client thread: return a non-empty reply.
        std::function<std::string(int id, const std::string &request)> onRequest;

        // Publisher thread: the world to broadcast.
        std::function<std::string()> buildWorld;

        // Extra messages broadcast before the world.
        std::function<std::vector<std::string>()> buildExtra;

        // Main thread: advance the world by dt of game time.
        std::function<void(float dt)> step;
    };

    Server(Engine &engine, Config config);

    // Blocks until stopped; false if a well-known port could not be bound.
    bool Run(const Hooks &hooks);
    void Stop();

    int ClientPort(int id) const { return config.clientPortBase + id; }
    int MaxClients() const { return config.maxClients; }
    bool IsConnected(int id) const;
    int ConnectedCount() const;
    int TimedOutCount() const { return timedOut.load(); }

private:
    void JoinLoop(const Hooks &hooks);
    void ClientLoop(const Hooks &hooks, int id);
    void PublishLoop(const Hooks &hooks);
    void Leave(const Hooks &hooks, int id);
    void ReapSilent(const Hooks &hooks);
    void Log(const char *fmt, ...) const;

    Engine &engine;
    Config config;

    std::atomic<bool> running{false};
    std::atomic<bool> bindFailed{false};
    std::vector<std::thread> clientThreads;

    // Client slot; its thread persists and serves later clients.
    struct Slot {
        bool connected = false;
        bool served = false;  // Has a thread and a bound port.
        uint64_t session = 0;
        long long lastHeardMs = 0;
    };
    mutable std::mutex slotsMutex;
    std::vector<Slot> slots;
    uint64_t nextSession = 1;
    std::atomic<int> timedOut{0};
};

} // namespace engine
