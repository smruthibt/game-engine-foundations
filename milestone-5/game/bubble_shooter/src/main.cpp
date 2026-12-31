// Bubble Shooter - CSC 581 Milestone 5, built on the Team 16 engine.
//
//   ./build/bubble_shooter/bin/bubble_shooter                 play
//   ... --seed N            a different colouring of the level
//   ... --w 1600 --h 900    window size (the 1920x1080 design space scales to fit)
//   ... --level NAME        a fixture board: nearwin danger specials endgame
//   ... --script NAME       scripted play with screenshots: intro tour victory defeat specials endgame restarts
//   ... --quit-after S      exit after S seconds of wall time
//   ... --no-focus-pause    keep running when the window loses focus
//   ... --no-intro          skip the rules card and start playing at once
//
// Engine use, in order: Engine::Init (window + renderer), Scaling (the
// design space fits the window), Engine::Run (events polled, Input refreshed,
// then update and render on this main thread), Engine::Stop, Engine::Shutdown.
// No background thread is used, so the World needs no mutex.
#include "BubbleGame.hpp"
#include "BubbleRenderer.hpp"
#include "DemoScript.hpp"

#include "engine/Engine.hpp"
#include "engine/GameKit.hpp"
#include "engine/Input.hpp"
#include "engine/Memory.hpp"
#include "engine/Scaling.hpp"

#include <SDL3/SDL_main.h>

#include <cstdio>
#include <string>

namespace {

void PrintPools(const bubble::BubbleGame &game, const char *when) {
    const engine::PoolStats b = game.BoardWorld().Objects().Stats();
    const engine::PoolStats f = game.FxWorld().Objects().Stats();
    std::printf("[pools] %s: board objects %zu/%zu (peak %zu, refused %zu), fx objects %zu/%zu (peak %zu, refused %zu)",
                when, b.inUse, b.capacity, b.peak, b.refused, f.inUse, f.capacity, f.peak, f.refused);
    size_t heap = game.BoardWorld().Objects().HeapLive() + game.FxWorld().Objects().HeapLive();
    for (const engine::PoolReport &r : engine::PoolReports()) heap += r.heapLive;
    std::printf(", component heap fallbacks %zu\n", heap);
    for (const engine::PoolReport &r : engine::PoolReports()) {
        std::printf("[pools]   %-10s %zu/%zu peak %zu refused %zu heapLive %zu\n", r.name.c_str(), r.stats.inUse,
                    r.stats.capacity, r.stats.peak, r.stats.refused, r.heapLive);
    }
}

} // namespace

int main(int argc, char **argv) {
    using namespace bubble;
    namespace kit = engine::kit;
    setvbuf(stdout, nullptr, _IOLBF, 0);

    if (kit::ArgFlag(argc, argv, "--help")) {
        std::printf("bubble_shooter [--seed N] [--w W --h H] [--level %s]\n"
                    "               [--script %s] [--quit-after S] [--no-focus-pause] [--no-intro]\n",
                    FixtureNames(), DemoScript::Names());
        return 0;
    }

    GameConfig config;
    config.seed = static_cast<uint32_t>(kit::ArgInt(argc, argv, "--seed", 581));
    const std::string level = kit::ArgText(argc, argv, "--level", "default");
    float descent = 0.0f;
    config.layout = FixtureLayout(level, &descent);
    if (descent > 0.0f) {
        config.descentPeriod = descent;
        config.descentPeriodMin = descent;
    }
    DemoScript script(kit::ArgText(argc, argv, "--script", ""));
    const double quitAfter = kit::ArgDouble(argc, argv, "--quit-after", -1.0);
    const bool focusPause = !kit::ArgFlag(argc, argv, "--no-focus-pause") && !script.Active();
    // The rules card opens the game; scripted runs skip it unless they are about it.
    config.showIntro = script.Active() ? script.ShowsIntro() : !kit::ArgFlag(argc, argv, "--no-intro");

    engine::Engine engine;
    if (!engine.Init("Bubble Shooter", kit::ArgInt(argc, argv, "--w", 1600), kit::ArgInt(argc, argv, "--h", 900))) return 1;
    // The game is laid out in the 1920x1080 design space; Proportional makes
    // the engine's scale factor fit that space into whatever the window is.
    if (engine::Scaling::GetMode() != engine::ScaleMode::Proportional) engine::Scaling::Toggle();
    engine.SetTargetFrameRate(120);

    // The game reads its frame delta, stamps its events and pauses on the
    // engine's own game timeline.
    BubbleGame game(engine.GetGameTime(), config);
    game.SetLog([](const std::string &line) { std::printf("[bubble] %s\n", line.c_str()); });
    BubbleRenderer view(engine.GetRenderer());
    std::printf("[bubble] level %s, seed %u, %d procedural textures, %d bubbles\n", level.c_str(), config.seed,
                view.TextureCount(), game.GetBoard().Count());
    PrintPools(game, "start");

    const Uint64 started = SDL_GetTicksNS();
    auto wallSeconds = [&] { return static_cast<double>(SDL_GetTicksNS() - started) / 1e9; };
    bool hadFocus = false;
    int lastRestarts = 0;
    std::vector<std::string> pendingShots;
    std::function<bool(SDL_Scancode)> keys;   // empty: InputEvents reads the keyboard itself
    if (script.Active()) keys = [&](SDL_Scancode k) { return script.IsDown(k) || engine::Input::IsKeyPressed(k); };

    engine.Run(
        [&](float dt) {
            // Engine::Run consumes SDL's event queue itself and forwards only
            // QUIT, so focus is read from the window's flags. Losing focus
            // pauses: SDL has released every key by then, and the game
            // refuses chords until both aim keys have been seen up again.
            const bool focused = (SDL_GetWindowFlags(engine.GetWindow()) & SDL_WINDOW_INPUT_FOCUS) != 0;
            if (focusPause && hadFocus && !focused) game.PauseForFocusLoss();
            hadFocus = focused;

            for (std::string &shot : script.Advance(wallSeconds())) pendingShots.push_back(std::move(shot));
            game.Frame(dt, keys);
            if (game.Restarts() != lastRestarts) {
                lastRestarts = game.Restarts();
                if (script.Active()) PrintPools(game, ("restart " + std::to_string(lastRestarts)).c_str());
            }
            if (game.QuitRequested() || script.Finished() || (quitAfter >= 0.0 && wallSeconds() >= quitAfter)) engine.Stop();
        },
        [&]() {
            int w = 0, h = 0;
            engine.GetWindowSize(&w, &h);
            view.Draw(game, View::For(w, h, engine.GetScale()), engine.GetGameTime().GetSeconds(), wallSeconds());
            for (const std::string &shot : pendingShots) kit::SaveShot(engine.GetRenderer(), shot);   // the finished frame
            pendingShots.clear();
        });

    PrintPools(game, "exit");
    std::printf("[bubble] final score %d, shots %d, restarts %d, precision activations %d, rejections %d\n", game.Score(),
                game.ShotsFired(), game.Restarts(), game.PrecisionActivations(), game.PrecisionRejections());
    engine.Shutdown();
    return 0;
}
