// INVADERS - a fixed shooter on the Team 16 engine, for the CSC 581
// Space Invaders assignment (Milestone 5, Section 4).
//
//   ./build/space_invaders/bin/space_invaders            play
//   ... --wave 4                                         start at a wave (1-4; 4 is the boss)
//   ... --seed 7                                         another deterministic game
//   ... --w 1920 --h 1080                                window size (the world is always 1920x1080)
//   ... --demo [--shots] [--speed 1.5] [--quit-after S]  the autopilot demo (scripted input) and its
//                                                        screenshots
//   ... --demo-lose                                      an autopilot that never fires: a defeat run
//   ... --stats                                          start with the pool readout on (TAB toggles it)
//
// Keys: Left/Right move, Space fires (hold), double-tap Left/Right dashes,
// P pauses, R restarts, Esc quits, TAB shows/hides the pool readout.
#include "Autopilot.hpp"
#include "Game.hpp"
#include "Sprites.hpp"
#include "View.hpp"

#include "engine/Engine.hpp"
#include "engine/GameKit.hpp"
#include "engine/Input.hpp"
#include "engine/Memory.hpp"
#include "engine/Scaling.hpp"

#include <SDL3/SDL_main.h>

#include <cstdio>
#include <memory>
#include <string>

using namespace engine;

namespace {

void PrintSummary(const si::Game &game) {
    const si::GameStats &st = game.Stats();
    const PoolStats objects = game.GetWorld().Objects().Stats();
    std::printf("[space_invaders] state=%s wave=%d score=%d lives=%d killed=%d shots=%d refused=%d dashes=%d "
                "(rejected cooldown=%d blocked=%d state=%d) strafes=%d (rejected cooldown=%d room=%d state=%d) "
                "pickups=%d/%d fx_skipped=%d restarts=%d\n",
                si::StateName(game.State()), game.WaveIndex() + 1, game.Score(), game.Lives(), st.enemiesKilled,
                st.shotsFired, st.shotsRefused, st.dashes, st.dashRejectedCooldown, st.dashRejectedBlocked,
                st.dashRejectedState, st.strafes, st.strafeRejectedCooldown, st.strafeRejectedRoom, st.strafeRejectedState,
                st.pickupsCollected, st.pickupsSpawned, st.effectsSkipped, st.restarts);
    std::printf("[space_invaders] boss hits=%d deflected=%d hp=%d/%d lives lost=%d waves cleared=%d\n", st.bossHits,
                st.bossDeflects, game.Boss().Hp(), game.Boss().MaxHp(), st.livesLost, st.wavesCleared);
    std::printf("[space_invaders] GameObject pool: in use %zu / %zu, peak %zu, refused %zu, heap-made %zu\n",
                objects.inUse, objects.capacity, objects.peak, objects.refused, game.GetWorld().Objects().HeapTotal());
    for (const PoolReport &r : PoolReports()) {
        std::printf("[space_invaders]   %-20s in use %3zu / %3zu  peak %3zu  heap-live %zu\n", r.name.c_str(),
                    r.stats.inUse, r.stats.capacity, r.stats.peak, r.heapLive);
    }
}

} // namespace

int main(int argc, char **argv) {
    const int width = kit::ArgInt(argc, argv, "--w", 1440);
    const int height = kit::ArgInt(argc, argv, "--h", 810);
    const int startWave = kit::ArgInt(argc, argv, "--wave", 0);
    const bool demo = kit::ArgFlag(argc, argv, "--demo");
    const bool demoLose = kit::ArgFlag(argc, argv, "--demo-lose");
    const bool shots = kit::ArgFlag(argc, argv, "--shots");
    const double quitAfter = kit::ArgDouble(argc, argv, "--quit-after", 0.0);
    const double speed = kit::ArgDouble(argc, argv, "--speed", 1.0);
    const std::string shotPrefix = kit::ArgText(argc, argv, "--shot-prefix", "");
    bool showStats = kit::ArgFlag(argc, argv, "--stats");   // the HUD's pool readout; TAB toggles it

    Engine engine;
    if (!engine.Init("Invaders", width, height)) return 1;
    // The world is laid out at the engine's 1920x1080 design resolution; the
    // engine's proportional mode fits it to whatever window we have.
    if (Scaling::GetMode() != ScaleMode::Proportional) Scaling::Toggle();
    engine.SetTargetFrameRate(kit::ArgInt(argc, argv, "--fps", 120));
    if (speed != 1.0) engine.GetGameTime().SetScale(speed);   // demo fast-forward, 0.5x-2.0x (Timeline clamps)

    int exitCode = 0;
    {
        // Everything that owns SDL textures or game objects lives in this
        // scope, so it is destroyed before Engine::Shutdown() destroys the
        // renderer: the Game (and its World) first, then the cache, then the
        // sprite textures.
        si::SpriteBank sprites(engine.GetRenderer());
        if (!sprites.Complete()) SDL_Log("[space_invaders] some sprites could not be made; they draw as flat colour");
        TextureCache textures;
        sprites.Register(textures);

        si::Config config;
        config.seed = static_cast<uint32_t>(kit::ArgInt(argc, argv, "--seed", 581));
        si::Game game(engine.GetGameTime(), config);

        std::unique_ptr<si::Autopilot> pilot;
        if (demo || demoLose) {
            pilot = std::make_unique<si::Autopilot>(demoLose);
            game.SetKeyboard([&pilot](SDL_Scancode key) { return pilot->IsDown(key); });
        }
        si::DemoScript script(shots, shotPrefix);
        si::View view;
        if (startWave > 0) game.DebugStartWave(startWave - 1);

        const Uint64 start = SDL_GetTicks();
        double lastReal = 0.0, fps = 0.0;
        engine.Run(
            [&](float dt) {
                const double real = static_cast<double>(SDL_GetTicks() - start) / 1000.0;
                const double frame = real - lastReal;
                lastReal = real;
                if (frame > 0.0) fps = fps * 0.95 + (1.0 / frame) * 0.05;

                // Menu keys: the engine's edge-detected input, read every
                // frame - including while gameplay time is paused.
                if (Input::IsKeyJustPressed(SDL_SCANCODE_ESCAPE)) engine.Stop();
                if (Input::IsKeyJustPressed(SDL_SCANCODE_P)) game.TogglePause(si::PauseReason::Player);
                if (Input::IsKeyJustPressed(SDL_SCANCODE_R)) game.Restart();
                if (Input::IsKeyJustPressed(SDL_SCANCODE_TAB)) showStats = !showStats;   // display only
                // Losing focus pauses: whatever happens to the keys in the
                // background is then dropped on resume (Game::ResetInputPipeline).
                const bool focused = (SDL_GetWindowFlags(engine.GetWindow()) & SDL_WINDOW_INPUT_FOCUS) != 0;
                if (!focused && !pilot) game.SetPaused(true, si::PauseReason::Focus);

                if (pilot) {
                    script.BeforeUpdate(game, real);
                    pilot->Think(game, real);
                    if (script.Finished()) engine.Stop();
                }
                game.Update(dt);
                if (quitAfter > 0.0 && real >= quitAfter) engine.Stop();
            },
            [&]() {
                si::ViewOptions options;
                options.fps = fps;
                options.showStats = showStats;
                view.Draw(engine.GetRenderer(), game, textures, sprites, engine.GetScale(),
                          engine.GetGameTime().GetSeconds(), static_cast<double>(SDL_GetTicks() - start) / 1000.0, options);
                script.AfterDraw(engine.GetRenderer());
            });

        PrintSummary(game);
        if (pilot) {
            std::printf("[space_invaders] autopilot double taps: %d, strafe chords: %d, screenshots: %zu\n", pilot->Taps(),
                        pilot->Strafes(), script.Taken().size());
        }
    }
    engine.Shutdown();
    return exitCode;
}
