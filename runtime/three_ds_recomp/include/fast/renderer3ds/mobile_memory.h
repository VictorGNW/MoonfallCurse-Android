#pragma once

#include <vulkan/vulkan.h>
#include <cstdint>
#include <optional>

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
} // namespace Fast::Renderer3ds
