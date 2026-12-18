#pragma once

#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>

namespace Fast::Renderer3ds {

// These capabilities belong to one physical device and one graphics queue
// family. Rebuild them at device creation, never cache a dynamic memory budget.
struct PicaTransferCapabilities {
    bool Compute = false;
    bool EncodeR32 = false;
    uint32_t MaxDimension = 0;
    uint32_t MaxGroupsX = 0;

    static constexpr PicaTransferCapabilities From(VkQueueFlags queue, VkFormatFeatureFlags r32,
                                                   const VkPhysicalDeviceLimits& limits) {
        constexpr VkFormatFeatureFlags required =
            VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
        const bool compute = (queue & VK_QUEUE_COMPUTE_BIT) != 0;
        return { compute, compute && (r32 & required) == required, limits.maxImageDimension2D,
                 limits.maxComputeWorkGroupCount[0] };
    }

    constexpr VkPipelineStageFlags Readers() const {
        VkPipelineStageFlags stages = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        if (Compute)
            stages |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        return stages;
    }
};

constexpr uint32_t PicaRawCopyWords(uint32_t bytes) {
    return bytes / 4U + (bytes % 4U != 0U);
}

// Decoded RGBA8/R32 texels are four bytes. Tightly packed levels therefore
// also satisfy Vulkan's four-byte offset alignment on the graphics queue.
inline std::optional<size_t> DecodedMipBytes(uint32_t width, uint32_t height, uint32_t levels) {
    if (!width || !height || !levels || levels > std::bit_width(std::max(width, height)))
        return {};
    size_t bytes = 0;
    for (uint32_t i = 0; i < levels; ++i) {
        const uint64_t pixels = uint64_t{ std::max(1U, width >> i) } * std::max(1U, height >> i);
        if (pixels > (SIZE_MAX - bytes) / 4U)
            return {};
        bytes += static_cast<size_t>(pixels) * 4U;
    }
    return bytes;
}

// Only for validated, complete chains of newly allocated images.
inline void FillMipCopies(std::span<VkBufferImageCopy> copies, VkDeviceSize offset, uint32_t width, uint32_t height) {
    for (uint32_t i = 0; i < copies.size(); ++i) {
        auto& copy = copies[i];
        copy = {};
        copy.bufferOffset = offset;
        copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
        copy.imageExtent = { width, height, 1U };
        offset += VkDeviceSize{ width } * height * 4U;
        width = std::max(1U, width / 2);
        height = std::max(1U, height / 2);
    }
}

// Consecutive subresources of one image. A later row upload must preserve
// preceding rows; only fresh levels may discard their previous contents.
inline void RecordMipTransfer(VkCommandBuffer command, VkBuffer source, VkImage image,
                              std::span<const VkBufferImageCopy> copies, bool preserve,
                              const PicaTransferCapabilities& capabilities) {
    const auto readers = capabilities.Readers();
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = preserve ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    const auto count = static_cast<uint32_t>(copies.size());
    barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, copies.front().imageSubresource.mipLevel, count, 0, 1 };
    barrier.srcAccessMask = preserve ? VkAccessFlags{ VK_ACCESS_SHADER_READ_BIT } : 0U;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, preserve ? readers : VkPipelineStageFlags{ VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT },
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    vkCmdCopyBufferToImage(command, source, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, count, copies.data());
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, readers, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}
} // namespace Fast::Renderer3ds
