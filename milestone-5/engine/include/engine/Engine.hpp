#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <functional>
#include <mutex>
#include <vector>

#include "engine/JobSystem.hpp"
#include "engine/Timeline.hpp"

namespace engine {

constexpr int DEFAULT_WINDOW_WIDTH = 1920;
constexpr int DEFAULT_WINDOW_HEIGHT = 1080;
constexpr SDL_Color DEFAULT_CLEAR_COLOR = {25, 60, 130, 255};

// Worker threads in the job pool, besides the main and background threads.
constexpr int DEFAULT_JOB_WORKERS = 2;

// Owns SDL, the window, the renderer and the main loop.
class Engine {
public:
    bool Init(const char *title, int width = DEFAULT_WINDOW_WIDTH, int height = DEFAULT_WINDOW_HEIGHT);

    // Initializes without a window or renderer (dedicated servers).
    bool InitHeadless();

    void Shutdown();

    SDL_Window *GetWindow() const { return window; }
    SDL_Renderer *GetRenderer() const { return renderer; }

    // Design resolution the game world is laid out in.
    int GetBaseWidth() const { return baseWidth; }
    int GetBaseHeight() const { return baseHeight; }

    void GetWindowSize(int *width, int *height) const;

    // World-to-screen scale for the current ScaleMode.
    float GetScale() const;

    // Game clock that drives frame deltas; pause or scale it to affect the whole simulation.
    Timeline &GetGameTime() { return gameTime; }
    const Timeline &GetGameTime() const { return gameTime; }

    // Number of loop passes, independent of game time.
    int64_t GetIterationCount() const { return iterationCount.load(); }

    Timeline &GetIterationTime() { return iterationTime; }
    const Timeline &GetIterationTime() const { return iterationTime; }

    void Clear(SDL_Color color = DEFAULT_CLEAR_COLOR);
    void Present();

    // Runs the windowed loop; backgroundUpdate runs on a second thread over a disjoint part of the world.
    void Run(const std::function<void(float deltaSeconds)> &update,
             const std::function<void()> &render,
             const std::function<void(float deltaSeconds)> &backgroundUpdate = nullptr);

    // Runs the loop without a window at tickHz (<= 0 runs uncapped).
    void RunHeadless(const std::function<void(float deltaSeconds)> &update,
                     int tickHz = 60,
                     const std::function<void(float deltaSeconds)> &backgroundUpdate = nullptr);

    // Guards world state shared between the main and background threads.
    std::mutex &GetWorldMutex() { return worldMutex; }

    JobSystem &GetJobs() { return jobs; }

    // Caps the frame rate; 0 leaves the loop uncapped.
    void SetTargetFrameRate(int hz);
    int GetTargetFrameRate() const { return targetFrameRate; }

    // Averages the frame delta over the last N frames; 1 disables smoothing.
    void SetDeltaSmoothing(int samples);
    int GetDeltaSmoothing() const { return deltaSamples; }

    // Ends the loop; safe from any thread.
    void Stop() { running = false; }

private:
    SDL_Window *window = nullptr;
    SDL_Renderer *renderer = nullptr;

    std::atomic<bool> running{false};
    std::mutex worldMutex;
    int baseWidth = DEFAULT_WINDOW_WIDTH;
    int baseHeight = DEFAULT_WINDOW_HEIGHT;

    float SmoothDelta(float raw);

    int targetFrameRate = 0;
    int deltaSamples = 1;
    std::vector<float> deltaWindow;
    size_t deltaNext = 0;
    size_t deltaFilled = 0;

    // Microsecond tics to avoid truncation drift.
    Timeline gameTime{nullptr, 1};

    std::atomic<int64_t> iterationCount{0};
    Timeline iterationTime{iterationCount, 1};

    JobSystem jobs{DEFAULT_JOB_WORKERS};
};

} // namespace engine
