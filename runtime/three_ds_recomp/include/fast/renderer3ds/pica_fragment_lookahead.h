#pragma once

#include "fast/renderer3ds/pica_shader_source_identity.h"
#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace Fast::Renderer3ds {

// Only the render thread owns this index. A worker owns a separate reference
// to its job. Hashes suppress redundant hints, never authorize shader reuse.
template<class Job>
class PicaFragmentLookahead {
  public:
    static constexpr size_t MaxJobs = 8;
    static constexpr size_t MaxIdentities = 2048;
    static constexpr size_t MaxSourceBytes = 128 * 1024;

    template<class Start>
    void Offer(PicaShaderSourceIdentity id, std::string_view source, Start start) {
        if (!id.Available() || id.Size != source.size() || source.size() > MaxSourceBytes ||
            mSeen.size() >= MaxIdentities || mSeen.contains(id.Id)) return;
        if (mJobs.size() >= MaxJobs) {
            // A variant may have switched to an instrumented program. Evict
            // only completed work. Its compiled binary stays in SpirvCache.
            auto it = mJobs.begin();
            while (it != mJobs.end() && !it->second->Task->Done()) ++it;
            if (it == mJobs.end()) return;
            mJobs.erase(it);
        }
        auto job = start();
        if (!job || !job->Task) return;
        mSeen.insert(id.Id);
        mJobs.emplace(id.Id, std::move(job));
    }

    std::shared_ptr<Job> Take(PicaShaderSourceIdentity id, std::string_view source) {
        auto found = mJobs.find(id.Id);
        if (found == mJobs.end() || found->second->FragmentSource != source) return {};
        auto job = std::move(found->second);
        mJobs.erase(found);
        return job;
    }

    void Reset() {
        mSeen.clear();
        mJobs.clear();
    }

  private:
    std::unordered_set<uint64_t> mSeen;
    std::unordered_map<uint64_t, std::shared_ptr<Job>> mJobs;
};
} // namespace Fast::Renderer3ds
