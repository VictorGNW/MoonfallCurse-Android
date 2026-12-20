#pragma once

#include <vulkan/vulkan.h>

#include <array>

namespace Fast::Renderer3ds {

// Shared by the candidate HAL probe (VK_NO_PROTOTYPES), preparation and
// rendering. Never call through the global Vulkan loader while probing a HAL.
struct PicaVulkanTargets {
    VkPhysicalDevice Physical;
    PFN_vkGetPhysicalDeviceFormatProperties FormatProperties;
    PFN_vkGetPhysicalDeviceImageFormatProperties ImageProperties;

    static constexpr VkImageUsageFlags Color = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    static constexpr VkImageUsageFlags Shadow = VK_IMAGE_USAGE_STORAGE_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    static constexpr VkImageUsageFlags Depth = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    bool Supports(VkFormat format, VkImageUsageFlags usage) const {
        VkImageFormatProperties limits{};
        return ImageProperties(Physical, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL,
                               usage, 0, &limits) == VK_SUCCESS &&
               (limits.sampleCounts & VK_SAMPLE_COUNT_1_BIT);
    }

    VkFormatFeatureFlags Features(VkFormat format) const {
        VkFormatProperties props{};
        FormatProperties(Physical, format, &props);
        return props.optimalTilingFeatures;
    }

    VkFormat DepthFormat() const {
        constexpr auto required = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        for (auto format : std::array{VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}) {
            if ((Features(format) & required) == required && (!ImageProperties || Supports(format, Depth)))
                return format;
        }
        return VK_FORMAT_UNDEFINED;
    }

    const char* MissingPanvkTarget() const {
        if (!FormatProperties || !ImageProperties) return "format queries";
        if (!Supports(VK_FORMAT_R8G8B8A8_UNORM, Color)) return "RGBA8 color target";
        if (!(Features(VK_FORMAT_R32_UINT) & VK_FORMAT_FEATURE_STORAGE_IMAGE_ATOMIC_BIT) ||
            !Supports(VK_FORMAT_R32_UINT, Shadow)) return "R32_UINT shadow atomics";
        if (DepthFormat() == VK_FORMAT_UNDEFINED) return "sampleable depth target";
        return nullptr;
    }
};

} // namespace Fast::Renderer3ds
