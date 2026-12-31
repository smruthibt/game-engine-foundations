// Browser stand-in for the engine's JobSystem.cpp. The web build has no
// threads, so RunAndWait runs every job on the calling thread.
#include "engine/JobSystem.hpp"

namespace engine {

JobSystem::JobSystem(int) {}
JobSystem::~JobSystem() = default;

void JobSystem::Submit(Job job) { jobs.push_back(std::move(job)); }

void JobSystem::RunAndWait() {
    for (Job &job : jobs) job();
    jobs.clear();
}

} // namespace engine
