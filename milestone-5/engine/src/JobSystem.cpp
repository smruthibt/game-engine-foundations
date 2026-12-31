#include "engine/JobSystem.hpp"

namespace engine {

JobSystem::JobSystem(int workerCount) {
    if (workerCount < 1) {
        workerCount = 1;
    }
    workers.reserve(static_cast<size_t>(workerCount));
    for (int i = 0; i < workerCount; ++i) {
        workers.emplace_back(&JobSystem::WorkerLoop, this);
    }
}

JobSystem::~JobSystem() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
    }
    wake.notify_all();
    for (std::thread &worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void JobSystem::Submit(Job job) {
    jobs.push_back(std::move(job));
}

// `count` is snapshotted with the generation, so indices are never checked against a stale count.
void JobSystem::Drain(size_t count) {
    while (true) {
        const size_t index = nextJobIndex.fetch_add(1);
        if (index >= count) {
            break;
        }
        jobs[index]();
        jobsFinished.fetch_add(1);
    }
}

void JobSystem::WorkerLoop() {
    uint64_t seen = 0;
    while (true) {
        size_t count = 0;
        {
            std::unique_lock<std::mutex> lock(mutex);
            wake.wait(lock, [&] { return stopping || generation != seen; });
            if (stopping) {
                return;
            }
            // Observing the generation and registering as awake happen under one lock.
            seen = generation;
            count = jobCount;
            ++acknowledged;
            ++draining;
        }

        Drain(count);

        {
            std::lock_guard<std::mutex> lock(mutex);
            --draining;
        }
        done.notify_all();
    }
}

void JobSystem::RunAndWait() {
    const size_t count = jobs.size();
    if (count == 0) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex);
        jobsFinished.store(0);
        nextJobIndex.store(0);
        jobCount = count;
        acknowledged = 0;
        ++generation;
    }
    wake.notify_all();

    // The calling thread works too.
    Drain(count);

    {
        std::unique_lock<std::mutex> lock(mutex);
        // Barrier: all jobs finished and every worker acknowledged and out of Drain().
        done.wait(lock, [&] {
            return jobsFinished.load() >= count &&
                   acknowledged == static_cast<int>(workers.size()) &&
                   draining == 0;
        });
    }

    jobs.clear();
}

} // namespace engine
