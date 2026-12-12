#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace Fast::Renderer {
// Stage large streaming outputs beside their destination. Close and
// validate the file before Publish. Abandoned outputs are cleaned up.
class StagedCacheFile {
  public:
    explicit StagedCacheFile(const std::filesystem::path& path);
    ~StagedCacheFile();
    StagedCacheFile(const StagedCacheFile&) = delete;
    StagedCacheFile& operator=(const StagedCacheFile&) = delete;
    const std::filesystem::path& Temporary() const { return mTemporary; }
    void Publish();

  private:
    std::filesystem::path mPath, mTemporary;
};

// Publish only a closed, complete file. Readers see either the old or new entry.
// This protects process interruptions, not power-loss durability of the filesystem.
bool WriteCacheFileAtomically(const std::filesystem::path& path,
                              std::span<const uint8_t> header,
                              std::span<const uint8_t> payload,
                              std::string* error = nullptr);
}
