#pragma once

#include "fast/backends/gpu_copy_image_pool.h"
#include <vulkan/vulkan.h>

#include <bit>
#include <unordered_map>

namespace Fast {

// Device-owned. The caller serializes access and destroys the cache only
// after all frames and borrowed texture records have been released.
class VulkanTextureSamplers {
    std::unordered_map<GpuCopySamplerKey, VkSampler, GpuCopySamplerKeyHash> mSamplers;

    // Every field that varies in BuildTextureSamplerInfo. LOD and filtering
    // have already been clamped to the image, settings and device limits.
    static GpuCopySamplerKey Key(const VkSamplerCreateInfo& info) {
        return {static_cast<uint32_t>(info.magFilter), static_cast<uint32_t>(info.minFilter),
                static_cast<uint32_t>(info.mipmapMode), static_cast<uint32_t>(info.addressModeU),
                static_cast<uint32_t>(info.addressModeV), static_cast<uint32_t>(info.addressModeW),
                std::bit_cast<uint32_t>(info.mipLodBias), std::bit_cast<uint32_t>(info.minLod),
                std::bit_cast<uint32_t>(info.maxLod), info.anisotropyEnable,
                std::bit_cast<uint32_t>(info.maxAnisotropy)};
    }

public:
    struct Lookup {
        VkSampler Handle = VK_NULL_HANDLE;
        bool Hit = false;
        VkResult Result = VK_SUCCESS;
    };

    Lookup Acquire(VkDevice device, const VkSamplerCreateInfo& info, size_t limit) {
        const auto key = Key(info);
        const auto found = mSamplers.find(key);
        if (found != mSamplers.end()) return {found->second, true};
        // A miss at the limit falls back to a private sampler. Never evict
        // a handle that can still be referenced by a recorded command.
        if (mSamplers.size() >= limit) return {};
        const auto entry = mSamplers.try_emplace(key).first;
        const auto result = vkCreateSampler(device, &info, nullptr, &entry->second);
        if (result != VK_SUCCESS) {
            mSamplers.erase(entry);
            return {VK_NULL_HANDLE, false, result};
        }
        return {entry->second};
    }

    void Destroy(VkDevice device) {
        if (device)
            for (auto& [key, sampler] : mSamplers) vkDestroySampler(device, sampler, nullptr);
        mSamplers.clear();
    }
};

} // namespace Fast
