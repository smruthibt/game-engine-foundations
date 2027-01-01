#pragma once

// An automated demo, for exercising the real executable without a person at
// the keyboard and for taking documentation screenshots. It is NOT
// playtesting.
//
// Autopilot is a simple bot that decides each frame which keys are "held"
// and hands them to the Game as its keyboard (Game::SetKeyboard), so its
// presses travel the same path a person's do: engine InputEvents ->
// "input" events -> SequenceEvents -> "sequence" -> dash. It double-taps
// for a dash by actually releasing and pressing the key on successive frames.
//
// DemoScript takes screenshots (the engine's kit::SaveShot) at chosen
// moments and drives the menu commands a person would: start from the title
// (the bot presses Space), pause and resume (P is a command, as from main).

#include "Game.hpp"

#include <SDL3/SDL.h>

#include <set>
#include <string>

namespace si {

class Autopilot {
public:
    // passive: never fires or dodges (for a defeat run).
    explicit Autopilot(bool passive = false) : passive(passive) {}
    void Think(const Game &game, double realSeconds);
    bool IsDown(SDL_Scancode key) const;
    int Taps() const { return taps; }
    int Strafes() const { return strafes; }

private:
    void StartTap(int direction);
    void StartStrafe(int direction);
    bool passive;
    bool left = false, right = false, fire = false;
    int tapFrames = 0;   // a double tap in progress: frames left of up, down, up, down
    int tapDir = 0;
    int taps = 0;
    int steer = 0;       // the direction it is holding, kept until it arrives (no key jitter)
    int strafeFrames = 0;   // a strafe chord in progress: all keys up, then direction + fire together
    int strafeDir = 0;
    int strafes = 0;
    double lastStrafe = -10.0;
    double lastFireToggle = 0.0;
    float lastBossX = 0.0f;      // to estimate the boss's speed and lead it
    double lastBossTime = -1.0;
    float bossVx = 0.0f;
};

class DemoScript {
public:
    DemoScript(bool takeShots, std::string prefix) : shots(takeShots), prefix(std::move(prefix)) {}
    // Before the frame's Update: may pause or resume the game.
    void BeforeUpdate(Game &game, double realSeconds);
    // After the frame is drawn (before it is presented): saves a pending shot.
    void AfterDraw(SDL_Renderer *renderer);
    bool Finished() const { return finished; }
    const std::set<std::string> &Taken() const { return taken; }

private:
    void Want(const std::string &name);
    bool shots;
    std::string prefix;
    std::set<std::string> taken;
    std::string pending;
    int lastDashes = 0;
    int dashFrames = -1;
    int lastStrafes = 0;
    int strafeFrames = -1;
    double pausedAt = -1.0;
    bool pausedOnce = false;
    double endAt = -1.0;
    bool finished = false;
};

} // namespace si
