#include "RaceReplay.hpp"
#include "FallenCogs.hpp"
#include "GameEvents.hpp"

#include <algorithm>
#include <cctype>

namespace clockwork {
using namespace engine;

namespace {
std::string Upper(std::string s) {
    for (char &c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
// A death's cause as a player would say it: the pit's trigger is the engine's "death-zone".
std::string DeathText(const std::string &cause) {
    return "death: " + (cause.empty() || cause == "death-zone" ? std::string("pit") : cause);
}
} // namespace

RaceReplay::RaceReplay(EventManager &m, Timeline &game, bool freeze, std::function<ObjectId()> runner)
    : manager(m), gameTime(game), freezeLive(freeze), localRunner(std::move(runner)),
      playbackClock(nullptr, game.GetTic()), recorder(m, REPLAY_KEEP_SECONDS), player(m, recorder, playbackClock) {
    handlers.push_back(manager.Register(events::INPUT, [this](const Event &e) { OnKey(e); }));
    handlers.push_back(manager.Register(std::vector<EventType>{events::DEATH, RACE_NOTICE}, [this](const Event &e) {
        // Practice simulates its own runner and raises its death here; a client hears
        // of it from the server.
        const bool death = e.Is(events::DEATH) ? !e.remote
                                               : e.remote && e.source == SOURCE_LOCAL && e.GetText("kind") == "death";
        if (death && localRunner && e.GetObject("object") == localRunner()) OnDeath();
    }));
    // ReplayPlayer registered for replay_play first, so playback has started (or found
    // nothing to play) by the time this runs.
    handlers.push_back(manager.Register(events::REPLAY_PLAY, [this](const Event &e) { OnPlay(e); }));
    handlers.push_back(manager.Register(events::REPLAY_FINISHED, [this](const Event &) {
        if (player.Playing()) return; // a newer replay_play has already started another
        killCam = false;
        if (frozen) { gameTime.Unpause(); frozen = false; }
    }));
    replayedHandler = player.Events().RegisterAll([this](const Event &e) { OnReplayed(e); });
    manager.Raise(Event(events::REPLAY_RECORD_START)); // the race is recorded from the start
}

RaceReplay::~RaceReplay() {
    for (auto id : handlers) manager.Unregister(id);
    player.Events().Unregister(replayedHandler);
    if (frozen) gameTime.Unpause();
}

void RaceReplay::Update(const World &live) {
    if (!frozen) recorder.Capture(live); // a frozen race has nothing new to record
    player.Update();
}

ReplayView RaceReplay::View() const {
    ReplayView v;
    v.recording = recorder.Recording();
    v.held = static_cast<float>(recorder.Seconds());
    v.playing = player.Playing();
    if (!v.playing) return v;
    v.killCam = killCam;
    v.paused = player.Paused();
    v.speed = static_cast<float>(player.Speed());
    v.progress = static_cast<float>(player.Progress());
    v.position = static_cast<float>(player.Position());
    v.length = length;
    if (!lastEvent.empty() && player.Position() - lastEventAt < 1.5) v.event = lastEvent;
    return v;
}

void RaceReplay::OnKey(const Event &e) {
    if (e.remote || !e.GetBool("down")) return;
    switch (static_cast<SDL_Scancode>(e.GetInt("key"))) {
    case SDL_SCANCODE_P:
        manager.Raise(Event(player.Playing() ? events::REPLAY_STOP : events::REPLAY_PLAY)); // play: the whole tape
        return;
    case SDL_SCANCODE_O:
        if (player.Playing()) manager.Raise(Event(player.Paused() ? events::REPLAY_RESUME : events::REPLAY_PAUSE));
        return;
    case SDL_SCANCODE_1: case SDL_SCANCODE_2: case SDL_SCANCODE_3: {
        const auto key = static_cast<SDL_Scancode>(e.GetInt("key"));
        const float speed = key == SDL_SCANCODE_1 ? 0.5f : key == SDL_SCANCODE_2 ? 1.0f : 2.0f;
        if (player.Playing()) manager.Raise(Event(events::REPLAY_SPEED).Float("speed", speed));
        return;
    }
    case SDL_SCANCODE_L:
        manager.Raise(Event(recorder.Recording() ? events::REPLAY_RECORD_STOP : events::REPLAY_RECORD_START));
        return;
    default: break;
    }
    const uint32_t moves = InputState::Left | InputState::Right | InputState::Jump;
    if (player.Playing() && (static_cast<uint32_t>(e.GetInt("button")) & moves) && player.Position() >= REPLAY_SKIP_GRACE)
        manager.Raise(Event(events::REPLAY_STOP));
}

void RaceReplay::OnDeath() {
    if (!recorder.Recording() || player.Playing() || pendingKillCam) return;
    pendingKillCam = manager.RaiseAfter(Event(events::REPLAY_PLAY)
                                            .Float("seconds", static_cast<float>(KILLCAM_SECONDS))
                                            .Float("speed", static_cast<float>(KILLCAM_SPEED))
                                            .Bool("killcam", true),
                                        KILLCAM_DELAY);
}

void RaceReplay::OnPlay(const Event &e) {
    const bool isKillCam = e.GetBool("killcam");
    // Any other replay overrides a kill cam still waiting on the Timeline.
    if (isKillCam) pendingKillCam = 0;
    else if (pendingKillCam) { manager.Cancel(pendingKillCam); pendingKillCam = 0; }
    if (!player.Playing()) return; // nothing recorded: replay_finished is on its way
    killCam = isKillCam;
    const double held = recorder.Seconds(), asked = e.GetFloat("seconds");
    length = static_cast<float>(asked > 0 ? std::min(asked, held) : held);
    lastEvent.clear();
    lastEventRank = 0;
    lastEventAt = -1e9;
    if (freezeLive && !frozen) { gameTime.Pause(); frozen = true; }
}

void RaceReplay::OnReplayed(const Event &e) {
    // Events playback reaches in the same frame are handled by priority, so a death can
    // come before the collision that caused it. The more important one keeps the line
    // for a moment.
    std::string text;
    int rank = 1;
    // A client's tape holds the server's notices rather than the events themselves, so a
    // notice reads the same as the event it reports.
    const std::string notice = e.Is(RACE_NOTICE) ? e.GetText("kind") : "";
    if (e.Is(events::DEATH) || notice == "death") { text = DeathText(e.GetText("cause")); rank = 3; }
    else if (e.Is(events::SPAWN) || notice == "spawn") { text = "spawn"; rank = 2; }
    else if (e.Is(COG_DROP) || notice == COG_DROP) text = "cog dropped";
    else if (e.Is(COG_TAKEN) || notice == COG_TAKEN) text = "cog taken";
    else if (e.Is(COG_RUST) || notice == COG_RUST) text = "cog rusted";
    else if (e.Is(events::CHORD)) text = "chord: " + e.GetText("name");
    else if (e.Is(RACE_NOTICE)) {
        text = notice;
        if (!e.GetText("meeting").empty()) text += ": " + e.GetText("meeting");
    } else if (e.Is(events::COLLISION)) {
        if (const GameObject *other = player.PlaybackWorld().Find(e.GetObject("b"))) {
            const std::string meeting = MeetingOf(*other, e.GetText("side"));
            if (!meeting.empty()) text = "collision: " + meeting;
        }
    }
    if (text.empty()) return; // landings, input and the like: not news
    const double now = player.Position();
    if (rank < lastEventRank && now - lastEventAt < 0.5) return;
    lastEvent = Upper(text);
    lastEventRank = rank;
    lastEventAt = now;
}

} // namespace clockwork
