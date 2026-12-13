#include "fast/renderer/spirv_cache.h"
#include "fast/renderer/cache_file.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <chrono>
#include <fstream>
#include <span>
#include <sstream>
#include <stdexcept>

namespace Fast::Renderer {
namespace {
constexpr uint32_t kMagic = 0x32565053, kVersion = 2, kSpirvMagic = 0x07230203;
constexpr size_t kHeaderBytes = 40;
using Clock = std::chrono::steady_clock;
uint64_t Elapsed(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
}
uint64_t Hash(std::span<const uint8_t> bytes, uint64_t seed = 14695981039346656037ULL) {
    for (auto byte : bytes) seed = (seed ^ byte) * 1099511628211ULL;
    return seed;
}
std::span<const uint8_t> Bytes(std::string_view value) {
    return {reinterpret_cast<const uint8_t*>(value.data()), value.size()};
}
void Append(std::vector<uint8_t>& bytes, uint64_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) bytes.push_back(static_cast<uint8_t>(value >> (8 * i)));
}
uint64_t Read(std::span<const uint8_t> bytes, size_t offset, size_t count) {
    uint64_t result = 0;
    for (size_t i = 0; i < count; ++i) result |= uint64_t{bytes[offset + i]} << (8 * i);
    return result;
}
bool ValidWords(std::span<const uint32_t> words) {
    if (words.size() < 5 || words[0] != kSpirvMagic || words[3] == 0 || words[4] != 0) return false;
    for (size_t offset = 5; offset < words.size();) {
        const size_t count = words[offset] >> 16;
        if (count == 0 || count > words.size() - offset) return false;
        offset += count;
    }
    return true;
}
}

void SpirvCache::Configure(std::filesystem::path directory, std::string compilerContract, size_t residentBudget) {
    mDirectory = directory.empty() ? directory : directory / "spirv-v2";
    mCompilerContract = std::move(compilerContract);
    std::lock_guard lock(mStatsMutex);
    mLastWriteError.clear();
    mStats = {};
    mResident.clear();
    mResidentBudget = residentBudget;
    mResidentBytes = 0;
}

std::filesystem::path SpirvCache::EntryPath(std::string_view source, SpirvStage stage) const {
    auto contract = mCompilerContract + "/" + std::to_string(static_cast<uint32_t>(stage));
    const auto first = Hash(Bytes(source), Hash(Bytes(contract)));
    const auto second = Hash(Bytes(contract), Hash(Bytes(source), 1099511628211ULL));
    std::ostringstream name;
    name << std::hex << first << '_' << second << ".spvc";
    return mDirectory / name.str();
}

bool SpirvCache::Load(const std::filesystem::path& path, std::string_view source,
                      SpirvStage stage, std::vector<uint32_t>& words) {
    words.clear();
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) return false;
    const auto reject = [&] {
        std::lock_guard lock(mStatsMutex);
        ++mStats.Rejected;
        return false;
    };
    if (size < kHeaderBytes || size > MaximumEntryBytes) return reject();
    std::ifstream input(path, std::ios::binary);
    std::array<uint8_t, kHeaderBytes> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size())) return reject();
    const auto count = Read(header, 20, 4);
    if (Read(header, 0, 4) != kMagic || Read(header, 4, 4) != kVersion ||
        Read(header, 8, 4) != static_cast<uint32_t>(stage) ||
        Read(header, 12, 4) != mCompilerContract.size() || Read(header, 16, 4) != source.size() ||
        count < 5 || Read(header, 24, 8) != size - kHeaderBytes ||
        mCompilerContract.size() + source.size() + count * 4 != size - kHeaderBytes) return reject();
    std::vector<uint8_t> data(static_cast<size_t>(size - kHeaderBytes));
    if (!input.read(reinterpret_cast<char*>(data.data()), data.size()) ||
        input.peek() != std::char_traits<char>::eof() || Hash(data) != Read(header, 32, 8)) return reject();
    const auto contractEnd = data.begin() + mCompilerContract.size();
    const auto sourceEnd = contractEnd + source.size();
    if (!std::equal(data.begin(), contractEnd, Bytes(mCompilerContract).begin()) ||
        !std::equal(contractEnd, sourceEnd, Bytes(source).begin())) return reject();
    std::vector<uint32_t> candidate;
    const auto offset = mCompilerContract.size() + source.size();
    if constexpr (std::endian::native == std::endian::little) {
        // The bytecode can be unaligned after the variable-size key.
        candidate.resize(static_cast<size_t>(count));
        std::memcpy(candidate.data(), data.data() + offset, data.size() - offset);
    } else {
        candidate.reserve(static_cast<size_t>(count));
        for (size_t pos = offset; pos < data.size(); pos += 4)
            candidate.push_back(static_cast<uint32_t>(Read(data, pos, 4)));
    }
    if (!ValidWords(candidate)) return reject();
    words = std::move(candidate);
    return true;
}

void SpirvCache::VisitForPrewarm(SpirvStage stage, const std::function<bool(size_t)>& wanted,
        const std::function<bool(std::string_view, std::vector<uint32_t>)>& visit) {
    if (!Enabled()) return;
    std::error_code ec;
    size_t examined = 0, budget = 8 * 1024 * 1024;
    for (std::filesystem::directory_iterator it(mDirectory, ec), end;
         !ec && it != end && examined++ < 2048; it.increment(ec)) {
        const auto& path = it->path();
        if (path.extension() != ".spvc" || !std::filesystem::is_regular_file(it->symlink_status(ec))) continue;
        const auto size = it->file_size(ec);
        if (ec || size < kHeaderBytes || size > budget) continue;
        std::ifstream file(path, std::ios::binary);
        std::array<uint8_t, kHeaderBytes> header{};
        if (!file.read(reinterpret_cast<char*>(header.data()), header.size())) continue;
        const auto length = Read(header, 16, 4);
        if (Read(header, 8, 4) != static_cast<uint32_t>(stage) ||
            Read(header, 12, 4) != mCompilerContract.size() || !length || length > 128 * 1024 ||
            kHeaderBytes + mCompilerContract.size() + length > size || !wanted(length)) continue;
        budget -= size;
        file.seekg(mCompilerContract.size(), std::ios::cur);
        std::string source(length, '\0');
        if (!file.read(source.data(), source.size()) || EntryPath(source, stage) != path) continue;
        std::vector<uint32_t> words;
        if (Load(path, source, stage, words) && visit(source, std::move(words))) break;
    }
}

bool SpirvCache::Store(const std::filesystem::path& path, std::string_view source,
                       SpirvStage stage, const std::vector<uint32_t>& words) {
    const uint64_t size = mCompilerContract.size() + source.size() + uint64_t{words.size()} * 4;
    if (size > MaximumEntryBytes - kHeaderBytes) {
        std::lock_guard lock(mStatsMutex);
        mLastWriteError = "shader cache entry exceeds storage limit";
        return false;
    }
    std::vector<uint8_t> payload;
    payload.reserve(static_cast<size_t>(size));
    const auto contract = Bytes(mCompilerContract);
    payload.insert(payload.end(), contract.begin(), contract.end());
    const auto text = Bytes(source);
    payload.insert(payload.end(), text.begin(), text.end());
    if constexpr (std::endian::native == std::endian::little) {
        const auto* first = reinterpret_cast<const uint8_t*>(words.data());
        payload.insert(payload.end(), first, first + words.size() * sizeof(uint32_t));
    } else {
        for (auto word : words) Append(payload, word, 4);
    }
    std::vector<uint8_t> header;
    Append(header, kMagic, 4); Append(header, kVersion, 4);
    Append(header, static_cast<uint32_t>(stage), 4);
    Append(header, mCompilerContract.size(), 4); Append(header, source.size(), 4);
    Append(header, words.size(), 4); Append(header, size, 8); Append(header, Hash(payload), 8);
    std::string error;
    const bool written = WriteCacheFileAtomically(path, header, payload, &error);
    std::lock_guard lock(mStatsMutex);
    mLastWriteError = std::move(error);
    return written;
}

std::vector<uint32_t> SpirvCache::Resolve(std::string_view source, SpirvStage stage, const Compile& compile) {
    // The preparation workers can discover the same shader in different
    // pipeline variants. Publish the result even when disk writes are disabled.
    // Never hold the registry lock during file I/O, shaderc or a wait.
    const Key key{stage, source};
    std::unique_lock lock(mStatsMutex);
    ++mStats.Requests;
    for (auto it = mResident.begin(); it != mResident.end(); ++it) {
        if (it->Stage == stage && it->Source == source) {
            ++mStats.MemoryHits;
            mResident.splice(mResident.begin(), mResident, it);
            return it->Words;
        }
    }
    const auto [entry, producer] = mPending.try_emplace(key);
    if (!producer) {
        ++mStats.Coalesced;
        if (!entry->second) entry->second.emplace();
        auto pending = entry->second->Future;
        lock.unlock();
        return pending.get();
    }
    lock.unlock();
    // Allocate the optional resident entry outside the registry lock.
    std::list<Resident> fresh;
    std::vector<uint32_t> words;
    std::exception_ptr failure;
    try {
        words = ResolveOnce(source, stage, compile);
    } catch (...) {
        failure = std::current_exception();
    }
    if (!failure && mResidentBudget && source.size() <= mResidentBudget &&
        words.size() <= (mResidentBudget - source.size()) / sizeof(uint32_t)) {
        try {
            fresh.push_back({stage, std::string(source), words});
        } catch (const std::bad_alloc&) {
            // Cache pressure must not lose a valid result or strand waiters.
        }
    }
    lock.lock();
    if (!fresh.empty()) {
        while (mResident.size() >= 32 || mResidentBytes > mResidentBudget - fresh.front().Bytes()) {
            mResidentBytes -= mResident.back().Bytes();
            mResident.pop_back();
        }
        mResidentBytes += fresh.front().Bytes();
        mResident.splice(mResident.begin(), fresh);
    }
    auto done = mPending.extract(entry);
    lock.unlock();
    if (auto& waiters = done.mapped()) {
        if (failure) waiters->Result.set_exception(failure);
        else waiters->Result.set_value(words);
    }
    if (failure) std::rethrow_exception(failure);
    return words;
}

std::vector<uint32_t> SpirvCache::ResolveOnce(std::string_view source, SpirvStage stage, const Compile& compile) {
    const auto count = [this](uint64_t SpirvCacheStats::*field, uint64_t value = 1) {
        std::lock_guard lock(mStatsMutex);
        mStats.*field += value;
    };
    const auto path = Enabled() ? EntryPath(source, stage) : std::filesystem::path{};
    std::vector<uint32_t> words;
    const auto readStart = Clock::now();
    const bool found = !path.empty() && Load(path, source, stage, words);
    count(&SpirvCacheStats::ReadNanoseconds, Elapsed(readStart));
    if (found) {
        count(&SpirvCacheStats::Hits);
        return words;
    }
    count(&SpirvCacheStats::Misses);
    count(&SpirvCacheStats::Compilations);
    const auto compileStart = Clock::now();
    try {
        words = compile();
        if (!ValidWords(words)) throw std::runtime_error("compiler returned malformed SPIR-V");
    } catch (...) {
        count(&SpirvCacheStats::CompileNanoseconds, Elapsed(compileStart));
        count(&SpirvCacheStats::CompilationFailures);
        throw;
    }
    count(&SpirvCacheStats::CompileNanoseconds, Elapsed(compileStart));
    if (!path.empty()) {
        const auto writeStart = Clock::now();
        count(Store(path, source, stage, words) ? &SpirvCacheStats::Writes : &SpirvCacheStats::WriteFailures);
        count(&SpirvCacheStats::WriteNanoseconds, Elapsed(writeStart));
    }
    return words;
}
}
