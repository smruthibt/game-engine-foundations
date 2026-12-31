#pragma once

#include "engine/EventManager.hpp"
#include "engine/Snapshot.hpp"
#include "engine/Timeline.hpp"
#include "engine/World.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace engine {

// Records events and world snapshots between replay_record_start and replay_record_stop.
class ReplayRecorder {
public:
    struct Frame {
        int64_t time;
        std::string snapshot;
    };
    struct Tape {
        std::vector<Frame> frames;
        std::vector<Event> events;
        int64_t start = 0, end = 0;
    };

    explicit ReplayRecorder(EventManager &manager, double keepSeconds = 0.0);
    ~ReplayRecorder();
    ReplayRecorder(const ReplayRecorder &) = delete;
    ReplayRecorder &operator=(const ReplayRecorder &) = delete;

    // Call once per frame on the game thread with the world locked.
    void Capture(const World &world);

    bool Recording() const { return recording; }
    const Tape &Data() const { return data; }
    double Seconds() const;  // Length of the recording.

private:
    void Trim(int64_t now);

    EventManager &manager;
    double keepSeconds;
    bool recording = false;
    Tape data;
    SnapshotEncoder encoder{SnapshotOptions(Encoding::Binary)};
    uint32_t tick = 0;
    EventManager::HandlerId handler = 0;
};

// Plays a recording on its own timeline and world, driven by replay control events.
class ReplayPlayer {
public:
    // `clock` is the game timeline playback is anchored to.
    ReplayPlayer(EventManager &manager, const ReplayRecorder &recorder, Timeline &clock);
    ~ReplayPlayer();
    ReplayPlayer(const ReplayPlayer &) = delete;
    ReplayPlayer &operator=(const ReplayPlayer &) = delete;

    // Advances playback, rebuilds the world and re-raises due events.
    void Update();

    bool Playing() const { return playing; }
    bool Paused() const { return timeline && timeline->IsPaused(); }
    double Speed() const { return timeline ? timeline->GetScale() : 1.0; }
    // Playback progress in [0, 1].
    double Progress() const;
    // Playback position in seconds.
    double Position() const;

    // World to draw while playing.
    World &PlaybackWorld() { return *world; }
    // Recorded events are re-raised here during playback.
    EventManager &Events() { return replayEvents; }

private:
    void Start(const Event &play);
    void Finish(bool stopped);

    EventManager &manager;
    const ReplayRecorder &recorder;
    Timeline &clock;

    bool playing = false;
    ReplayRecorder::Tape copy;  // Frozen at start so recording can continue.
    std::unique_ptr<Timeline> timeline;
    std::unique_ptr<World> world;
    std::unique_ptr<SnapshotDecoder> decoder;
    int64_t from = 0, to = 0;  // Played range in recording time.
    size_t nextFrame = 0, nextEvent = 0;
    EventManager replayEvents;
    std::vector<EventManager::HandlerId> handlers;
};

} // namespace engine
