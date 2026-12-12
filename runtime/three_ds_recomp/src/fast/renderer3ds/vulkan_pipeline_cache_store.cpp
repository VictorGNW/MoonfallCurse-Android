#include "fast/renderer3ds/vulkan_pipeline_cache_store.h"
#include "fast/renderer/cache_file.h"

#include <algorithm>
#include <fstream>
#include <new>

namespace Fast::Renderer3ds {
namespace {
constexpr uint32_t kMagic = 0x4f335650U;
constexpr uint32_t kVersion = 2U;
constexpr size_t kHeaderBytes = 56U;

void Append(std::vector<uint8_t>& bytes, uint64_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) bytes.push_back(static_cast<uint8_t>(value >> (8U * i)));
}
uint64_t Read(std::span<const uint8_t> bytes, size_t offset, size_t count) {
    uint64_t value = 0;
    for (size_t i = 0; i < count; ++i) value |= uint64_t{bytes[offset + i]} << (8U * i);
    return value;
}
constexpr uint64_t kOffsetBasis = 1469598103934665603ULL;
uint64_t Checksum(std::span<const uint8_t> bytes, uint64_t hash = kOffsetBasis) {
    for (auto byte : bytes) hash = (hash ^ byte) * 1099511628211ULL;
    return hash;
}
}

VulkanPipelineCacheHeader MakePipelineCacheHeader(const VkPhysicalDeviceProperties& properties) {
    VulkanPipelineCacheHeader result;
    result.VendorId = properties.vendorID;
    result.DeviceId = properties.deviceID;
    result.DriverVersion = properties.driverVersion;
    std::copy_n(properties.pipelineCacheUUID, VK_UUID_SIZE, result.Uuid.begin());
    return result;
}

template <class Allocate>
static bool ReadCache(const std::filesystem::path& path, const VulkanPipelineCacheHeader& expected,
                      uint64_t maximumBytes, Allocate allocate) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size <= kHeaderBytes || size - kHeaderBytes > maximumBytes || size - kHeaderBytes > SIZE_MAX) return false;
    std::ifstream input(path, std::ios::binary);
    std::array<uint8_t, kHeaderBytes> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size())) return false;
    if (Read(header, 0, 4) != kMagic || Read(header, 4, 4) != kVersion ||
        Read(header, 8, 4) != expected.RendererAbi ||
        Read(header, 12, 4) != expected.VendorId || Read(header, 16, 4) != expected.DeviceId ||
        Read(header, 20, 4) != expected.DriverVersion ||
        !std::equal(expected.Uuid.begin(), expected.Uuid.end(), header.begin() + 24) ||
        Read(header, 40, 8) != size - kHeaderBytes) return false;
    // Verify in cache-sized chunks instead of rereading a large cold payload.
    auto remaining = allocate(static_cast<size_t>(size - kHeaderBytes));
    if (remaining.empty()) return false;
    uint64_t hash = kOffsetBasis;
    while (!remaining.empty()) {
        auto block = remaining.first(std::min<size_t>(remaining.size(), 256 * 1024));
        if (!input.read(reinterpret_cast<char*>(block.data()), block.size())) return false;
        hash = Checksum(block, hash);
        remaining = remaining.subspan(block.size());
    }
    return input.peek() == std::char_traits<char>::eof() && hash == Read(header, 48, 8);
}

bool LoadPipelineCacheInput(const std::filesystem::path& path, const VulkanPipelineCacheHeader& expected,
                            PipelineCacheInput& data, uint64_t maximumBytes) {
    data = {};
    PipelineCacheInput candidate;
    if (!ReadCache(path, expected, maximumBytes, [&](size_t size) {
            // No zero pass over hundreds of MiB. The driver sees only a
            // complete, identity-checked and checksum-verified payload.
            candidate.Bytes.reset(new (std::nothrow) uint8_t[size]);
            candidate.Size = candidate.Bytes ? size : 0;
            return std::span<uint8_t>(candidate.Bytes.get(), candidate.Size);
        })) return false;
    data = std::move(candidate);
    return true;
}

bool LoadPipelineCacheData(const std::filesystem::path& path, const VulkanPipelineCacheHeader& expected,
                           std::vector<uint8_t>& data, uint64_t maximumBytes) {
    data.clear();
    std::vector<uint8_t> candidate;
    if (!ReadCache(path, expected, maximumBytes, [&](size_t size) {
            candidate.resize(size);
            return std::span<uint8_t>(candidate);
        })) return false;
    data = std::move(candidate);
    return true;
}

bool StorePipelineCacheData(const std::filesystem::path& path,
                            const VulkanPipelineCacheHeader& identity,
                            std::span<const uint8_t> data, std::string* error,
                            uint64_t maximumBytes) {
    try {
        if (path.empty() || data.empty() || data.size() > maximumBytes)
            throw std::runtime_error("invalid pipeline cache path or size");
        std::vector<uint8_t> header;
        Append(header, kMagic, 4); Append(header, kVersion, 4);
        Append(header, identity.RendererAbi, 4); Append(header, identity.VendorId, 4);
        Append(header, identity.DeviceId, 4); Append(header, identity.DriverVersion, 4);
        header.insert(header.end(), identity.Uuid.begin(), identity.Uuid.end());
        Append(header, data.size(), 8); Append(header, Checksum(data), 8);
        return Renderer::WriteCacheFileAtomically(path, header, data, error);
    } catch (const std::exception& exception) {
        if (error) *error = exception.what();
        return false;
    }
}
} // namespace Fast::Renderer3ds
