#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <optional>
#include <array>
#include <span>
#include <cstring>

namespace Fast::Renderer3ds {

constexpr VkMemoryPropertyFlags kMappedUpload =
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

// A small host-visible BAR on a discrete device is not evidence of UMA.
// Keep resource-specific memoryTypeBits and required flags authoritative.
inline std::optional<uint32_t> SharedUploadType(const VkPhysicalDeviceMemoryProperties& memory,
                                                uint32_t bits, VkMemoryPropertyFlags required) {
    const auto want = required | kMappedUpload | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        const auto flags = memory.memoryTypes[i].propertyFlags;
        if ((bits & (1u << i)) && (flags & want) == want &&
            !(flags & (VK_MEMORY_PROPERTY_PROTECTED_BIT | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT)))
            return i;
    }
    return std::nullopt;
}

inline constexpr uint64_t kMobileArenaBytes = 16ull << 20;
inline constexpr uint64_t kDefaultArenaBytes = 64ull << 20;

// A burst of texture uploads need not permanently size both frame slots.
// Consider only complete low-demand windows, never one quiet frame.
inline bool TrimVertexArena(uint64_t capacity, uint64_t used, uint32_t& idle) {
    if (capacity <= kMobileArenaBytes || used > kMobileArenaBytes / 2) {
        idle = 0;
        return false;
    }
    if (++idle < 300) return false;
    idle = 0;
    return true;
}

inline bool FitsUpload(uint64_t capacity, uint64_t offset, uint64_t bytes) {
    return offset <= capacity && bytes <= capacity - offset;
}

// Keep one CPU copy per binding and slot. A coherent upload heap may be
// write-combined, so never read mapped GPU memory to compare a new draw.
// Mask represents the Android gradient word patched after the upload.
template<size_t Capacity>
struct RecentUniform {
    std::array<uint8_t, Capacity> Bytes{};
    uint64_t Offset = 0;
    size_t Size = 0;
    uint32_t Mask = 0;

    void Reset() { Size = 0; }

    void Remember(uint64_t offset, std::span<const uint8_t> bytes, uint32_t mask = 0) {
        Size = bytes.size() <= Capacity ? bytes.size() : 0;
        if (Size) std::memcpy(Bytes.data(), bytes.data(), Size);
        Offset = offset;
        Mask = mask;
    }

    bool Matches(uint64_t used, std::span<const uint8_t> bytes, uint32_t mask = 0) const {
        return Size && Size == bytes.size() && Mask == mask && FitsUpload(used, Offset, Size) &&
               std::memcmp(Bytes.data(), bytes.data(), Size) == 0;
    }
};

} // namespace Fast::Renderer3ds
