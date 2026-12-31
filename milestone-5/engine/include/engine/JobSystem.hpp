#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace engine {

// Persistent worker pool; Submit and RunAndWait must be called from a single producer thread.
class JobSystem {
public:
    using Job = std::function<void()>;

    explicit JobSystem(int workerCount);
    ~JobSystem();

    JobSystem(const JobSystem &) = delete;
    JobSystem &operator=(const JobSystem &) = delete;

    void Submit(Job job);

    // Runs all submitted jobs on the pool and the caller, then clears the list.
    void RunAndWait();

    int WorkerCount() const { return static_cast<int>(workers.size()); }

private:
    void WorkerLoop();

    // Claims job indices atomically until the list is exhausted.
    void Drain(size_t count);

    std::vector<Job> jobs;

    std::atomic<size_t> nextJobIndex{0};
    std::atomic<size_t> jobsFinished{0};

    // Guards the fields below.
    std::mutex mutex;
    std::condition_variable wake;
    std::condition_variable done;
    size_t jobCount = 0;  // Current frame's job count.
    uint64_t generation = 0;  // Incremented once per RunAndWait.
    int acknowledged = 0;  // Workers that have woken for this generation.
    int draining = 0;  // Workers currently inside Drain().
    bool stopping = false;

    std::vector<std::thread> workers;
};

} // namespace engine
