#include "fast/renderer/cache_file.h"

#include <fstream>
#include <random>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Fast::Renderer {
StagedCacheFile::StagedCacheFile(const std::filesystem::path& path) : mPath(path), mTemporary(path) {
    if (path.empty()) throw std::runtime_error("empty cache path");
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::random_device random;
    mTemporary += "." + std::to_string(random()) + "." + std::to_string(random()) + ".tmp";
}

StagedCacheFile::~StagedCacheFile() {
    std::error_code ignored;
    if (!mTemporary.empty()) std::filesystem::remove(mTemporary, ignored);
}

void StagedCacheFile::Publish() {
#ifdef _WIN32
    if (!MoveFileExW(mTemporary.c_str(), mPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cache atomic replacement failed");
#else
    std::filesystem::rename(mTemporary, mPath);
#endif
    mTemporary.clear();
}

bool WriteCacheFileAtomically(const std::filesystem::path& path,
                              std::span<const uint8_t> header,
                              std::span<const uint8_t> payload, std::string* error) {
    try {
        StagedCacheFile file(path);
        std::ofstream output(file.Temporary(), std::ios::binary | std::ios::trunc);
        if (!header.empty()) output.write(reinterpret_cast<const char*>(header.data()), header.size());
        if (!payload.empty()) output.write(reinterpret_cast<const char*>(payload.data()), payload.size());
        output.flush();
        if (!output) throw std::runtime_error("cache write failed");
        output.close();
        if (!output) throw std::runtime_error("cache close failed");
        file.Publish();
        if (error) error->clear();
        return true;
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}
}
