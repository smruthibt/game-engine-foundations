#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

namespace engine {

// Hierarchical clock anchored to real time, another timeline or a counter; supports pause and scale.
class Timeline {
public:
    static constexpr double MIN_SCALE = 0.5;
    static constexpr double MAX_SCALE = 2.0;

    // Real time is measured in microseconds.
    static constexpr int64_t MICROSECONDS_PER_SECOND = 1000000;

    // A null anchor means real time; tic is anchor tics per tic.
    explicit Timeline(Timeline *anchor = nullptr, int64_t tic = 1);

    // Anchored to a monotonically increasing counter that outlives this timeline.
    explicit Timeline(const std::atomic<int64_t> &counter, int64_t tic = 1);

    // Elapsed tics, excluding paused time.
    int64_t GetTime() const;

    // Elapsed seconds regardless of tic size; zero for counter-anchored timelines.
    double GetSeconds() const;

    double SecondsPerTic() const;

    void Pause();
    void Unpause();
    bool IsPaused() const;

    // Clamped to [MIN_SCALE, MAX_SCALE].
    void SetScale(double newScale);
    double GetScale() const;
    // Rate relative to wall time, including ancestors.
    double EffectiveScale() const;

    void SetTic(int64_t newTic);
    int64_t GetTic() const;

    // Real-time clock in microseconds, shared across processes.
    static int64_t RealTimeNow();

    // Re-zeroes the timeline at a point on the anchor's clock so processes can agree on time.
    void SetOrigin(int64_t anchorTime);

private:
    int64_t ReadAnchor() const;

    int64_t Accumulated() const;

    int64_t RootUnitsPerTic() const;

    // Caller must hold `mutex`.
    void Accumulate() const;

    Timeline *anchor = nullptr;
    const std::atomic<int64_t> *counter = nullptr;
    int64_t tic;

    mutable int64_t accumulated;  // Scaled time owed, in root units.
    mutable int64_t lastSample;  // Anchor reading at the last sample, in root units.

    // Fractional root unit carried between scaled steps.
    mutable double carry = 0.0;

    bool paused;
    double scale;

    mutable std::mutex mutex;
};

} // namespace engine
