#pragma once

#include "Game.hpp"
#include "engine/Replay.hpp"

#include <functional>
#include <string>
#include <vector>

namespace clockwork {

// Milestone 4, Part 1.3 in the game: the engine's ReplayRecorder and ReplayPlayer,
// driven entirely by events.
//
//   - Recording starts with the race (a "replay_record_start" event) and keeps the last
//     REPLAY_KEEP_SECONDS. L raises "replay_record_stop", or "replay_record_start" to
//     record a fresh clip by hand.
//   - Kill cam: when the local runner's death is handled ("death" in practice
//     modes, the server's "race_notice" of kind "death" in client-server mode), a
//     "replay_play" for the last KILLCAM_SECONDS is raised KILLCAM_DELAY later on the
//     game's Timeline, so it shows the hit and the runner going down. It asks for
//     KILLCAM_SPEED, so those 3 s play in slow motion over 6 s; 1/2/3 still change it.
//   - Keys, as input events like every other key: P plays the whole tape or stops it,
//     O pauses and resumes, 1/2/3 set 0.5x/1x/2x. A run or jump key skips a replay that
//     has played for REPLAY_SKIP_GRACE seconds (not straight away, so a key mashed at
//     the moment of death does not skip the kill cam).
//   - In practice the live race freezes during playback: the game's Timeline is paused,
//     so the simulation gets no time and delayed events (the pending spawn) wait. The
//     playback has its own real-time clock, so pausing the game does not pause it. In a
//     network race the race goes on: nothing is paused and recording continues.
//   - The recorded events are raised again on the player's own EventManager as playback
//     reaches them. The overlay names them; the live game never sees them.
inline constexpr double REPLAY_KEEP_SECONDS = 8.0;
inline constexpr double KILLCAM_SECONDS = 3.0;
inline constexpr double KILLCAM_DELAY = 0.4;
inline constexpr double KILLCAM_SPEED = 0.5;
inline constexpr double REPLAY_SKIP_GRACE = 0.3;

class RaceReplay {
public:
    // `gameTime` is the Timeline that stamps the manager's events; it must be anchored
    // to real time. With `freezeLive` (practice) it is paused while a replay plays.
    // `localRunner` names this window's runner, whose death starts the kill cam.
    RaceReplay(engine::EventManager &manager, engine::Timeline &gameTime, bool freezeLive,
               std::function<engine::ObjectId()> localRunner);
    ~RaceReplay();
    RaceReplay(const RaceReplay &) = delete;
    RaceReplay &operator=(const RaceReplay &) = delete;

    // Once a frame, after Handle() and the race's step, with the world locked: records
    // the live world (unless it is frozen for playback) and moves playback on.
    void Update(const engine::World &live);

    bool Playing() const { return player.Playing(); }
    // The live race must not be stepped: practice, while a replay plays.
    bool FreezesLive() const { return frozen; }
    // What to draw instead of the live world while Playing().
    engine::World &PlaybackWorld() { return player.PlaybackWorld(); }
    ReplayView View() const;
    const engine::ReplayRecorder &Recorder() const { return recorder; }

private:
    void OnKey(const engine::Event &e);
    void OnDeath();
    void OnPlay(const engine::Event &e);
    void OnReplayed(const engine::Event &e);

    engine::EventManager &manager;
    engine::Timeline &gameTime;
    bool freezeLive;
    std::function<engine::ObjectId()> localRunner;
    engine::Timeline playbackClock; // real time, in gameTime's tics; the game never pauses it
    engine::ReplayRecorder recorder;
    engine::ReplayPlayer player;    // after the recorder: it registers for replay_play first

    bool frozen = false;            // gameTime paused for this playback
    bool killCam = false;
    float length = 0;               // seconds of recording being played
    uint64_t pendingKillCam = 0;    // sequence of a scheduled kill cam, to cancel it
    std::string lastEvent;          // the last recorded event playback raised again
    int lastEventRank = 0;          // 3 death, 2 spawn, 1 anything else worth naming
    double lastEventAt = -1e9;      // playback position when it did
    std::vector<engine::EventManager::HandlerId> handlers;
    engine::EventManager::HandlerId replayedHandler = 0;
};

} // namespace clockwork
