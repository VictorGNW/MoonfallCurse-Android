#define VK_NO_PROTOTYPES
#include "fast/renderer3ds/pica_vulkan_targets.h"

#include <cassert>
#include <cstdio>

namespace {
using Fast::Renderer3ds::PicaVulkanTargets;

VkFormat unsupported = VK_FORMAT_UNDEFINED;
bool atomics = true, sampledDepth = true, singleSample = true;

VKAPI_ATTR void VKAPI_CALL Formats(VkPhysicalDevice, VkFormat format, VkFormatProperties* props) {
    if (format == VK_FORMAT_R32_UINT) {
        if (atomics) props->optimalTilingFeatures |= VK_FORMAT_FEATURE_STORAGE_IMAGE_ATOMIC_BIT;
    } else {
        props->optimalTilingFeatures = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
        if (sampledDepth) props->optimalTilingFeatures |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Images(VkPhysicalDevice, VkFormat format, VkImageType type,
    VkImageTiling tiling, VkImageUsageFlags usage, VkImageCreateFlags flags, VkImageFormatProperties* props) {
    assert(type == VK_IMAGE_TYPE_2D && tiling == VK_IMAGE_TILING_OPTIMAL && !flags);
    assert(usage & VK_IMAGE_USAGE_SAMPLED_BIT);
    assert(usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (format == VK_FORMAT_R32_UINT) {
        assert(usage & VK_IMAGE_USAGE_STORAGE_BIT);
    } else {
        assert(usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        assert(usage & (format == VK_FORMAT_R8G8B8A8_UNORM ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                                                          : VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT));
    }
    if (format == unsupported) return VK_ERROR_FORMAT_NOT_SUPPORTED;
    props->sampleCounts = singleSample ? VK_SAMPLE_COUNT_1_BIT : VK_SAMPLE_COUNT_4_BIT;
    return VK_SUCCESS;
}
} // namespace

int main() {
    PicaVulkanTargets targets{VK_NULL_HANDLE, Formats, Images};
    assert(!targets.MissingPanvkTarget() && targets.DepthFormat() == VK_FORMAT_D32_SFLOAT);
    unsupported = VK_FORMAT_D32_SFLOAT;
    assert(!targets.MissingPanvkTarget() && targets.DepthFormat() == VK_FORMAT_D32_SFLOAT_S8_UINT);
    targets.ImageProperties = nullptr;
    assert(targets.MissingPanvkTarget() && targets.DepthFormat() == VK_FORMAT_D32_SFLOAT);
    targets.ImageProperties = Images;
    unsupported = VK_FORMAT_R8G8B8A8_UNORM;
    assert(targets.MissingPanvkTarget());
    unsupported = VK_FORMAT_R32_UINT;
    assert(targets.MissingPanvkTarget());
    unsupported = VK_FORMAT_UNDEFINED;
    atomics = false;
    assert(targets.MissingPanvkTarget());
    atomics = true;
    sampledDepth = false;
    assert(targets.MissingPanvkTarget() && targets.DepthFormat() == VK_FORMAT_UNDEFINED);
    sampledDepth = true;
    singleSample = false;
    assert(targets.MissingPanvkTarget());
    targets.FormatProperties = nullptr;
    assert(targets.MissingPanvkTarget());
    std::puts("PanVK candidate target and depth selection tests passed");
}
