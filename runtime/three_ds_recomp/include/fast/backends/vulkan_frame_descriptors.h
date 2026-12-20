#pragma once

#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace Fast {

// Only the direct Vulkan draws use these sets. PanVK allocates metadata and
// descriptor storage up front for maxSets, even when NRI handles every draw.
// One instance per frame slot. No reset/free until that slot's fence signals.
class VulkanFrameDescriptors {
    static constexpr std::array<uint32_t, 5> kBlocks{64, 192, 768, 1024, 2048};
    static constexpr uint32_t kDefaultSets = 4096;
    struct Pool {
        VkDescriptorPool Handle = VK_NULL_HANDLE;
        uint32_t Used = 0;
        uint32_t Idle = 0;
    };
    std::array<Pool, kBlocks.size()> mPools{};
    uint32_t mCurrent = 0;
    uint32_t mSets = 0;
    uint32_t mPeakSets = 0;
    bool mOnDemand = false;

    VkResult Create(VkDevice device, uint32_t index) {
        const uint32_t count = mOnDemand ? kBlocks[index] : kDefaultSets;
        // The direct PICA layout uses nine combined samplers. Scanout uses
        // eleven, and can occupy a whole small pool by itself.
        const std::array sizes{
            VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, count * (mOnDemand ? 11U : 9U)},
            VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, count},
            VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, count * 7U},
            VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, count},
            VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, count},
        };
        VkDescriptorPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.maxSets = count;
        info.poolSizeCount = static_cast<uint32_t>(sizes.size());
        info.pPoolSizes = sizes.data();
        VkDescriptorPool handle = VK_NULL_HANDLE;
        const auto result = vkCreateDescriptorPool(device, &info, nullptr, &handle);
        if (result == VK_SUCCESS) mPools[index].Handle = handle;
        return result;
    }

public:
    VkResult Initialize(VkDevice device, bool onDemand) {
        mOnDemand = onDemand;
        return onDemand ? VK_SUCCESS : Create(device, 0);
    }

    VkResult Allocate(VkDevice device, VkDescriptorSetLayout layout, VkDescriptorSet& set) {
        VkDescriptorSetAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &layout;
        for (;;) {
            auto& pool = mPools[mCurrent];
            if (!pool.Handle) {
                const auto result = Create(device, mCurrent);
                if (result != VK_SUCCESS) return result;
            }
            info.descriptorPool = pool.Handle;
            const auto result = mOnDemand && pool.Used == kBlocks[mCurrent]
                ? VK_ERROR_OUT_OF_POOL_MEMORY : vkAllocateDescriptorSets(device, &info, &set);
            if (result == VK_SUCCESS) {
                ++pool.Used;
                ++mSets;
                mPeakSets = std::max(mPeakSets, mSets);
                return VK_SUCCESS;
            }
            // Never retry a device failure or a layout that cannot fit an
            // empty pool. Earlier sets remain live across command prefixes.
            if (!mOnDemand || !pool.Used || mCurrent + 1 >= mPools.size() ||
                (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL))
                return result;
            ++mCurrent;
        }
    }

    VkResult Reset(VkDevice device) {
        for (auto& pool : mPools) {
            if (!pool.Handle) continue;
            if (pool.Used || !mOnDemand) {
                const auto result = vkResetDescriptorPool(device, pool.Handle, 0);
                if (result != VK_SUCCESS) return result;
                pool.Used = pool.Idle = 0;
            } else if (++pool.Idle >= 120) {
                vkDestroyDescriptorPool(device, pool.Handle, nullptr);
                pool = {};
            }
        }
        mCurrent = mSets = 0;
        return VK_SUCCESS;
    }

    uint32_t PeakSets() const { return mPeakSets; }
    uint32_t Capacity() const {
        uint32_t count = 0;
        for (uint32_t i = 0; i < mPools.size(); ++i)
            if (mPools[i].Handle) count += mOnDemand ? kBlocks[i] : kDefaultSets;
        return count;
    }

    void Destroy(VkDevice device) {
        for (auto& pool : mPools)
            if (pool.Handle) vkDestroyDescriptorPool(device, pool.Handle, nullptr);
        *this = {};
    }
};

} // namespace Fast
