#pragma once

#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace Fast::Renderer {

// Optional Forge workers share a queue with a sequential fallback. A thread
// quota can be reached partway through startup. Never unwind a vector of
// joinable threads, including when a progress callback throws.
class PreparationThreads {
  public:
    ~PreparationThreads() {
        Join();
    }

    template <class Work> bool TryStart(Work&& work) {
        try {
            mWorkers.emplace_back(std::forward<Work>(work));
            return true;
        } catch (const std::system_error&) { return false; }
    }

    void Join() {
        for (auto& thread : mWorkers)
            thread.join();
        mWorkers.clear();
    }

  private:
    std::vector<std::thread> mWorkers;
};

} // namespace Fast::Renderer
