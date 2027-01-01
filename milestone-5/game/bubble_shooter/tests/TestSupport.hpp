#pragma once

// Shared by the game's tests. In the style of the engine's own tests: each
// check prints PASS or FAIL, and the program ends with ALL PASS or FAILED.
//
// Time is deterministic: a Timeline anchored to a counter the test advances
// (as the engine's own tests do), counting microseconds, so the
// EventManager stamps, chord windows and pause behave exactly as on the
// engine's real-time game timeline, but repeatably.

#include "BubbleGame.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

namespace test {

inline int failures = 0;
inline int checks = 0;

inline void Check(bool ok, const std::string &name, double a = 0, double b = 0) {
    ++checks;
    if (ok) std::printf("  PASS  %s\n", name.c_str());
    else std::printf("  FAIL  %s   (%g, %g)\n", name.c_str(), a, b), ++failures;
}

inline void Section(const char *name) { std::printf("\n%s\n", name); }

inline int Finish() {
    std::printf("\n%s (%d checks, %d failure%s)\n", failures ? "FAILED" : "ALL PASS", checks, failures,
                failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

inline bool Near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

constexpr float DT = 1.0f / 120.0f;
constexpr float DEG = 3.14159265358979f / 180.0f;

// A game on a counting clock, driven frame by frame with a scripted keyboard.
struct Harness {
    std::atomic<int64_t> micros{0};
    engine::Timeline clock{micros, 1};
    bubble::BubbleGame game;
    std::set<SDL_Scancode> keys;
    double seconds = 0.0;   // time the test has advanced, paused or not

    static bubble::GameConfig Prepare(bubble::GameConfig config) {
        config.secondsPerTic = 1e-6;   // the counter counts microseconds
        return config;
    }
    explicit Harness(bubble::GameConfig config = {}) : game(clock, Prepare(std::move(config))) {}

    void Step(float dt = DT) {
        micros += static_cast<int64_t>(std::llround(static_cast<double>(dt) * 1e6));
        seconds += dt;
        game.Frame(dt, [this](SDL_Scancode k) { return keys.count(k) != 0; });
    }
    void Run(float duration, float dt = DT) {
        const int frames = static_cast<int>(std::lround(duration / dt));
        for (int i = 0; i < frames; ++i) Step(dt);
    }
    void Down(SDL_Scancode k) { keys.insert(k); }
    void Up(SDL_Scancode k) { keys.erase(k); }
    // LEFT and RIGHT together: the precision chord.
    void DownBoth() { Down(SDL_SCANCODE_LEFT); Down(SDL_SCANCODE_RIGHT); }
    void UpBoth() { Up(SDL_SCANCODE_LEFT); Up(SDL_SCANCODE_RIGHT); }
    // Down for a few frames, then up: one press.
    void Tap(SDL_Scancode k, int frames = 3) {
        Down(k);
        for (int i = 0; i < frames; ++i) Step();
        Up(k);
        Step();
    }
    // Fires at `degrees` and runs until the shot resolves (or `limit` seconds).
    bool FireAt(float degrees, float limit = 3.0f) {
        game.SetAim(degrees * DEG);
        if (!game.Fire()) return false;
        float t = 0.0f;
        while (game.ShotInFlight() && t < limit) {
            Step();
            t += DT;
        }
        return !game.ShotInFlight();
    }
};

// The angle (degrees from straight up) from the launcher to a cell's centre.
inline float AngleTo(const bubble::BubbleGame &game, bubble::Cell c) {
    const engine::Vec2 p = game.GetBoard().Grid().Center(c, game.GetLayout());
    return std::atan2(p.x - bubble::LAUNCHER_X, bubble::LAUNCHER_Y - p.y) / DEG;
}

inline size_t ComponentHeapLive() {
    size_t heap = 0;
    for (const engine::PoolReport &r : engine::PoolReports()) heap += r.heapLive;
    return heap;
}

} // namespace test
