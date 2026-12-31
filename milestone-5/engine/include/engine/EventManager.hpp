#pragma once

#include "engine/Event.hpp"
#include "engine/Timeline.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <exception>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace engine {

// Interface alternative to function handlers.
class EventHandler {
public:
    virtual ~EventHandler() = default;
    virtual void OnEvent(const Event &event) = 0;
};

// Timed priority queue of events; Raise is thread-safe, Handle runs on the caller's thread.
class EventManager {
public:
    using Handler = std::function<void(const Event &)>;
    using HandlerId = uint64_t;
    // Returns true to take an event instead of queuing it locally.
    using Router = std::function<bool(Event &)>;

    // `clock` stamps events and must outlive the manager.
    explicit EventManager(const Timeline *clock = nullptr) : clock(clock) {}

    void SetClock(const Timeline *timeline);
    void SetTime(int64_t tics);  // Only used without a clock.
    // Tic length used when the clock cannot provide one.
    void SetSecondsPerTic(double seconds);
    int64_t Now() const;
    double SecondsPerTic() const;

    HandlerId Register(const EventType &type, Handler handler);
    HandlerId Register(const std::vector<EventType> &types, Handler handler);
    HandlerId Register(const EventType &type, EventHandler *handler);
    HandlerId RegisterAll(Handler handler);  // Receives every type after type-specific handlers.
    bool Unregister(HandlerId id);
    size_t HandlerCount(const EventType &type) const;

    // Queues an event; returns its sequence, or 0 if rejected by capacity.
    uint64_t Raise(Event event, int64_t delayTics = 0);
    // Delay in seconds of clock time.
    uint64_t RaiseAfter(Event event, double delaySeconds);

    // Dispatches due events by priority, age, time, then sequence; one thread at a time.
    size_t Handle(int lowestPriority = PRIORITY_LOW);

    // Cancels a queued event that has not started dispatching.
    bool Cancel(uint64_t sequence);
    // Queue and per-Handle limits; 0 means unlimited.
    void SetLimits(size_t maxQueued, size_t maxPerHandle);
    // Called when a handler throws; dispatch continues.
    void SetErrorHandler(std::function<void(const Event &, std::exception_ptr)> handler);
    uint64_t RejectedCount() const { return rejected.load(); }
    uint64_t HandlerFailureCount() const { return handlerFailures.load(); }
    double ClockRate() const;
    size_t Pending() const;
    void Clear();
    void SetRouter(Router router);

    // Logs every raise and handle, for debugging event chains.
    void SetLog(std::function<void(const std::string &)> log);

    uint64_t RaisedCount() const { return raised.load(); }
    uint64_t HandledCount() const { return handled.load(); }

private:
    struct Entry {
        HandlerId id;
        Handler handler;
    };

    const Timeline *clock = nullptr;
    std::atomic<int64_t> manualTime{0};
    double manualSecondsPerTic = 0.0;

    mutable std::mutex mutex;
    std::map<std::pair<int64_t, uint64_t>, Event> queue;  // Keyed by (due time, sequence).
    std::unordered_map<uint32_t, std::vector<Entry>> handlers;
    std::vector<Entry> everyType;
    HandlerId nextHandler = 1;
    uint64_t nextSequence = 1;
    Router router;
    std::function<void(const std::string &)> log;

    size_t maxQueued = 65536, maxPerHandle = 1024, reserved = 0;
    std::function<void(const Event &, std::exception_ptr)> errorHandler;
    std::atomic<uint64_t> raised{0}, handled{0}, rejected{0}, handlerFailures{0};
};

} // namespace engine
