#pragma once

// Scripted play, for exercising the real game window without a person at
// the keyboard and for taking the screenshots in README.md.
//
// A script is a list of timed key holds, screenshots and a quit, on real
// (wall) time since the window opened. The keys it holds are fed through
// engine::InputEvents::Update's `isDown` override - the one the engine
// provides for tests and replays - so a scripted LEFT+RIGHT goes through the
// same input events, ChordEvents and press events as a real one. The real
// keyboard still works alongside it.
//
// Fixture levels are small predefined boards (Board::Load format) that put
// the game into a state worth checking: one shot from victory, one descent
// from defeat, a bomb chain, a board of nothing but specials.

#include "BubbleGame.hpp"

#include <SDL3/SDL.h>

#include <set>
#include <string>
#include <vector>

namespace bubble {

// Empty when `name` is "default" or unknown (the real level). `descent`
// is set to a shorter period where the fixture needs one.
std::vector<std::string> FixtureLayout(const std::string &name, float *descent);
const char *FixtureNames();

class DemoScript {
public:
    // An unknown or empty name gives a script that does nothing.
    explicit DemoScript(const std::string &name);
    static const char *Names();

    bool Active() const { return !steps.empty(); }
    // Whether this script opens on the rules card (the others start in play).
    bool ShowsIntro() const { return intro; }
    // Advances to `seconds` of wall time; returns the screenshot names due.
    std::vector<std::string> Advance(double seconds);
    bool IsDown(SDL_Scancode key) const { return held.count(key) != 0; }
    bool Finished() const { return finished; }

private:
    struct Step {
        double at;
        enum Kind { Down, Up, Shot, Quit } kind;
        SDL_Scancode key;
        std::string shot;
    };
    void Tap(double at, SDL_Scancode key, double length = 0.06);
    void Hold(double from, double to, SDL_Scancode key);
    void Chord(double at, double gap, double length);
    void Shot(double at, const char *name);
    void Quit(double at);

    std::vector<Step> steps;
    size_t nextStep = 0;
    std::set<SDL_Scancode> held;
    bool finished = false;
    bool intro = false;
};

} // namespace bubble
