#pragma once

// A tiny test kit in the engine tests' style (PASS/FAIL lines, ALL PASS or
// FAILED, exit code), plus a Harness: a Game on a clock the test owns.
//
// The clock is an engine Timeline anchored to a counter of microseconds. Each
// Step(dt) adds exactly dt to the counter and calls Game::Update(dt), so the
// event timeline (sequence gaps) and the simulation advance together,
// deterministically, at whatever fixed step the test chooses. Pausing the
// game pauses that Timeline, exactly as it pauses Engine::GetGameTime() in
// the real game: the counter keeps going, the Timeline stops counting it.
// The keyboard is a set of keys the test presses and releases.

#include "Game.hpp"

#include "engine/Components.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>

namespace sitest {

inline int failures = 0;
inline int checks = 0;

inline void Check(bool ok, const char *name, double a = 0.0, double b = 0.0) {
    ++checks;
    if (ok) {
        std::printf("  PASS  %s\n", name);
    } else {
        std::printf("  FAIL  %s   (%g, %g)\n", name, a, b);
        ++failures;
    }
}

inline void Section(const char *name) { std::printf("\n%s\n", name); }

inline int Finish(const char *suite) {
    std::printf("\n%s: %s (%d checks, %d failure%s)\n", suite, failures ? "FAILED" : "ALL PASS", checks, failures,
                failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}

inline bool Near(double a, double b, double eps = 1e-3) { return std::fabs(a - b) <= eps; }

constexpr float DT60 = 1.0f / 60.0f;

// No enemy fire and a still formation: player-side tests stay deterministic
// and nothing shoots the turret unless the test says so.
inline si::Config Quiet() {
    si::Config c;
    c.enemyFire = false;
    c.formationMoves = false;
    return c;
}

struct Harness {
    std::atomic<int64_t> micros{0};
    engine::Timeline clock{micros, 1};
    std::set<SDL_Scancode> keys;
    std::unique_ptr<si::Game> game;

    explicit Harness(const si::Config &cfg = Quiet()) {
        game = std::make_unique<si::Game>(clock, cfg);
        game->SetKeyboard([this](SDL_Scancode k) { return keys.count(k) != 0; });
    }

    si::Game &G() { return *game; }
    const si::Config &Cfg() const { return game->GetConfig(); }

    void Step(float dt = DT60) {
        micros += static_cast<int64_t>(std::llround(static_cast<double>(dt) * 1e6));
        game->Update(dt);
    }
    void Run(double seconds, float dt = DT60) {
        const long steps = std::lround(seconds / static_cast<double>(dt));
        for (long i = 0; i < steps; ++i) Step(dt);
    }
    // Runs until `done` or `limit` seconds; returns whether it happened.
    template <class F>
    bool RunUntil(F &&done, double limit, float dt = DT60) {
        const long steps = std::lround(limit / static_cast<double>(dt));
        for (long i = 0; i < steps; ++i) {
            if (done()) return true;
            Step(dt);
        }
        return done();
    }

    void Press(SDL_Scancode k) { keys.insert(k); }
    void Release(SDL_Scancode k) { keys.erase(k); }
    // Down for one frame, up for one frame.
    void Tap(SDL_Scancode k, float dt = DT60) {
        Press(k);
        Step(dt);
        Release(k);
        Step(dt);
    }

    // From the title straight into wave 1's combat.
    void ToPlaying(float dt = DT60) {
        game->Start();
        RunUntil([this] { return game->State() == si::GameState::Playing; }, 10.0, dt);
    }

    float PlayerX() const { return game->PlayerBox().x; }
};

template <class T>
int Count(const engine::World &world) {
    int n = 0;
    world.Each<T>([&n](const engine::GameObject &, const T &) { ++n; });
    return n;
}

inline int CountShots(const engine::World &world, si::Team team) {
    int n = 0;
    world.Each<si::Projectile>([&](const engine::GameObject &, const si::Projectile &p) {
        if (p.team == team) ++n;
    });
    return n;
}

} // namespace sitest
