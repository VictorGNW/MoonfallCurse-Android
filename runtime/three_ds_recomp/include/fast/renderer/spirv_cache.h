#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <list>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Fast::Renderer {
enum class SpirvStage : uint32_t { Vertex = 1, Fragment = 2, Compute = 3 };

struct SpirvCacheStats {
    uint64_t Requests = 0, Hits = 0, Misses = 0, Rejected = 0;
    uint64_t MemoryHits = 0; // separate from disk hits
    uint64_t Coalesced = 0; // joined an identical in-flight request
    uint64_t Compilations = 0, CompilationFailures = 0;
    uint64_t Writes = 0, WriteFailures = 0;
    uint64_t CompileNanoseconds = 0, ReadNanoseconds = 0, WriteNanoseconds = 0;
};

// Resolve may run on preparation threads (different sources concurrently);
// Configure belongs to the owner. Separate instances/processes may share its
// directory. No GPU objects, title metadata, profile queue or shutdown-only
// persistence.
class SpirvCache {
  public:
    using Compile = std::function<std::vector<uint32_t>()>;
    static constexpr uint64_t MaximumEntryBytes = 16 * 1024 * 1024;
    void Configure(std::filesystem::path directory, std::string compilerContract, size_t residentBudget = 0);
    std::vector<uint32_t> Resolve(std::string_view source, SpirvStage stage, const Compile& compile);
    // Background prewarm only. A recipe cannot supply paths or bytecode.
    using PrewarmFilter = std::function<bool(SpirvStage, size_t)>;
    using PrewarmVisitor = std::function<bool(SpirvStage, std::string_view, std::vector<uint32_t>)>;
    void VisitForPrewarm(const PrewarmFilter& wanted, const PrewarmVisitor& visit);
    SpirvCacheStats Stats() const {
        std::lock_guard lock(mStatsMutex);
        return mStats;
    }
    std::string LastWriteError() const {
        std::lock_guard lock(mStatsMutex);
        return mLastWriteError;
    }
    bool Enabled() const { return !mDirectory.empty() && !mCompilerContract.empty(); }

  private:
    std::vector<uint32_t> ResolveOnce(std::string_view source, SpirvStage stage, const Compile& compile);
    // The producer keeps source alive until erasing its entry, including on
    // failure. Compare the entire source, never just a file-name hash.
    using Key = std::pair<SpirvStage, std::string_view>;
    struct Waiters {
        std::promise<std::vector<uint32_t>> Result;
        std::shared_future<std::vector<uint32_t>> Future = Result.get_future().share();
    };
    std::map<Key, std::optional<Waiters>> mPending;
    // Optional per-session reuse across PICA shader pairs. Full keys and stage
    // match within a configuration, even when the disk cache is unavailable.
    struct Resident {
        SpirvStage Stage;
        std::string Source;
        std::vector<uint32_t> Words;
        size_t Bytes() const { return Source.size() + Words.size() * sizeof(uint32_t); }
    };
    std::list<Resident> mResident;
    size_t mResidentBudget = 0, mResidentBytes = 0;
    std::filesystem::path EntryPath(std::string_view source, SpirvStage stage) const;
    struct Scan {
        const PrewarmFilter& Wanted;
        const PrewarmVisitor& Visit;
        size_t Remaining = 8 * 1024 * 1024;
    };
    bool Load(const std::filesystem::path& path, std::string_view source, SpirvStage stage,
              std::vector<uint32_t>& words, Scan* scan = nullptr);
    bool Store(const std::filesystem::path& path, std::string_view source,
               SpirvStage stage, const std::vector<uint32_t>& words);
    std::filesystem::path mDirectory;
    std::string mCompilerContract, mLastWriteError;
    mutable std::mutex mStatsMutex;
    SpirvCacheStats mStats;
};
}
