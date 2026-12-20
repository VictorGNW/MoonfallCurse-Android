#include "fast/backends/vulkan_frame_descriptors.h"
#include "fast/backends/vulkan_bcn_astc.h"
#include "fast/backends/vulkan_texture_samplers.h"

#include <cassert>
#include <cstdio>
#include <utility>

// Record the real Vulkan arguments and inject failures without a GPU.
namespace {
uint32_t created, live, resets, allocations;
VkResult createResult = VK_SUCCESS, allocateResult = VK_SUCCESS, resetResult = VK_SUCCESS;
uint32_t samplersPerSet = 11;
uint32_t samplerCreates, samplerDestroys;
VkResult samplerResult = VK_SUCCESS;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateSampler(
    VkDevice, const VkSamplerCreateInfo*, const VkAllocationCallbacks*, VkSampler* sampler) {
    if (samplerResult != VK_SUCCESS) return std::exchange(samplerResult, VK_SUCCESS);
    *sampler = VkSampler(uintptr_t(++samplerCreates));
    return VK_SUCCESS;
}

extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroySampler(VkDevice, VkSampler sampler, const VkAllocationCallbacks*) {
    assert(sampler && samplerDestroys < samplerCreates);
    ++samplerDestroys;
}

static void TestTextureSamplers(VkDevice device) {
    Fast::VulkanTextureSamplers cache;
    VkSamplerCreateInfo base{};
    base.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerResult = VK_ERROR_OUT_OF_HOST_MEMORY;
    assert(cache.Acquire(device, base, 1).Result == VK_ERROR_OUT_OF_HOST_MEMORY);
    const auto first = cache.Acquire(device, base, 1);
    assert(first.Handle && !first.Hit);
    for (unsigned i = 0; i < 1024; ++i) {
        const auto hit = cache.Acquire(device, base, 1);
        assert(hit.Hit && hit.Handle == first.Handle);
    }
    assert(samplerCreates == 1 && !samplerDestroys);
    const auto distinct = [&](auto member, auto value) {
        auto other = base;
        other.*member = value;
        // New ordinary states fall back at the limit. GPU copies can still
        // cache this state, which an ordinary texture may later borrow.
        assert(!cache.Acquire(device, other, 1).Handle);
        const auto added = cache.Acquire(device, other, SIZE_MAX);
        assert(!added.Hit && added.Handle && added.Handle != first.Handle);
        assert(cache.Acquire(device, other, 1).Handle == added.Handle);
    };
    distinct(&VkSamplerCreateInfo::magFilter, VK_FILTER_LINEAR);
    distinct(&VkSamplerCreateInfo::minFilter, VK_FILTER_LINEAR);
    distinct(&VkSamplerCreateInfo::mipmapMode, VK_SAMPLER_MIPMAP_MODE_LINEAR);
    distinct(&VkSamplerCreateInfo::addressModeU, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    distinct(&VkSamplerCreateInfo::addressModeV, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    distinct(&VkSamplerCreateInfo::addressModeW, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    distinct(&VkSamplerCreateInfo::mipLodBias, -0.0f);
    distinct(&VkSamplerCreateInfo::minLod, 1.0f);
    distinct(&VkSamplerCreateInfo::maxLod, 1.0f);
    distinct(&VkSamplerCreateInfo::anisotropyEnable, VK_TRUE);
    distinct(&VkSamplerCreateInfo::maxAnisotropy, 4.0f);
    assert(samplerCreates == 12 && !samplerDestroys);
    cache.Destroy(device);
    cache.Destroy(device);
    assert(samplerDestroys == samplerCreates);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorPool(
    VkDevice, const VkDescriptorPoolCreateInfo* info, const VkAllocationCallbacks*, VkDescriptorPool* pool) {
    assert(info->maxSets && info->poolSizeCount == 5);
    assert(info->pPoolSizes[0].type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    assert(info->pPoolSizes[0].descriptorCount == info->maxSets * samplersPerSet);
    assert(info->pPoolSizes[2].descriptorCount == info->maxSets * 7);
    if (createResult != VK_SUCCESS) return std::exchange(createResult, VK_SUCCESS);
    *pool = VkDescriptorPool(uintptr_t(++created));
    ++live;
    return VK_SUCCESS;
}

extern "C" VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorPool(
    VkDevice, VkDescriptorPool pool, const VkAllocationCallbacks*) {
    assert(pool && live);
    --live;
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkResetDescriptorPool(
    VkDevice, VkDescriptorPool pool, VkDescriptorPoolResetFlags flags) {
    assert(pool && !flags);
    ++resets;
    return std::exchange(resetResult, VK_SUCCESS);
}

extern "C" VKAPI_ATTR VkResult VKAPI_CALL vkAllocateDescriptorSets(
    VkDevice, const VkDescriptorSetAllocateInfo* info, VkDescriptorSet* set) {
    assert(info->descriptorPool && info->descriptorSetCount == 1 && *info->pSetLayouts);
    if (allocateResult != VK_SUCCESS) return std::exchange(allocateResult, VK_SUCCESS);
    *set = VkDescriptorSet(uintptr_t(++allocations));
    return VK_SUCCESS;
}

static void TestBcnCapabilities() {
    using namespace Fast::BcnAstc;
    VkPhysicalDeviceFeatures core{};
    VkPhysicalDeviceVulkan12Features v12{};
    core.textureCompressionASTC_LDR = v12.shaderInt8 = VK_TRUE;
    const auto format = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                        VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    constexpr auto panvk = VK_DRIVER_ID_MESA_PANVK;
    const auto supported = [&] { return SelectEncoder(true, true, true, panvk, core, v12, format); };
    assert(supported() == Encoder::Float32);
    for (auto driver : {VK_DRIVER_ID_ARM_PROPRIETARY, VK_DRIVER_ID_MESA_TURNIP, VK_DRIVER_ID_SAMSUNG_PROPRIETARY})
        assert(SelectEncoder(true, true, true, driver, core, v12, format) == Encoder::None);
    assert(SelectEncoder(false, true, true, panvk, core, v12, format) == Encoder::None);
    assert(SelectEncoder(true, false, true, panvk, core, v12, format) == Encoder::None);
    assert(SelectEncoder(true, true, false, panvk, core, v12, format) == Encoder::None);
    for (auto bit : {VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT,
                     VK_FORMAT_FEATURE_TRANSFER_DST_BIT})
        assert(SelectEncoder(true, true, true, panvk, core, v12, format & ~bit) == Encoder::None);
    v12.shaderFloat16 = VK_TRUE;
    assert(supported() == Encoder::Float16);
    assert(SelectEncoder(true, true, true, VK_DRIVER_ID_ARM_PROPRIETARY, core, v12, format) == Encoder::Float16);
    v12.shaderInt8 = VK_FALSE;
    assert(supported() == Encoder::None);
    v12.shaderInt8 = VK_TRUE;
    core.textureCompressionASTC_LDR = VK_FALSE;
    assert(supported() == Encoder::None);
    static_assert(CanPush(true, Encoder::Float32, true, 2));
    static_assert(!CanPush(true, Encoder::Float32, true, 1));
    static_assert(!CanPush(true, Encoder::Float16, false, 32));
    static_assert(!CanPush(true, Encoder::None, true, 32));
    static_assert(!CanPush(false, Encoder::Float16, true, 32));
}

int main() {
    TestBcnCapabilities();
    Fast::VulkanFrameDescriptors arena;
    const auto device = VkDevice(uintptr_t(1));
    TestTextureSamplers(device);
    const auto layout = VkDescriptorSetLayout(uintptr_t(1));
    VkDescriptorSet set{};
    const auto allocate = [&] { return arena.Allocate(device, layout, set); };
    assert(arena.Initialize(device, true) == VK_SUCCESS);
    assert(arena.Reset(device) == VK_SUCCESS && !created && !resets && !arena.Capacity());
    createResult = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    assert(allocate() == VK_ERROR_OUT_OF_DEVICE_MEMORY && !live);
    for (uint32_t i = 1; i <= 4096; ++i) {
        assert(allocate() == VK_SUCCESS && set);
        const uint32_t expected = i <= 64 ? 64 : i <= 256 ? 256 : i <= 1024 ? 1024 : i <= 2048 ? 2048 : 4096;
        assert(arena.Capacity() == expected && arena.PeakSets() == i);
    }
    assert(allocate() == VK_ERROR_OUT_OF_POOL_MEMORY && allocations == 4096);
    assert(live == 5 && !resets);
    assert(arena.Reset(device) == VK_SUCCESS && resets == 5);
    // Reuse existing blocks on a fragmented mixed-layout allocation.
    assert(allocate() == VK_SUCCESS);
    allocateResult = VK_ERROR_FRAGMENTED_POOL;
    assert(allocate() == VK_SUCCESS && created == 5);
    allocateResult = VK_ERROR_DEVICE_LOST;
    assert(allocate() == VK_ERROR_DEVICE_LOST && created == 5);
    resetResult = VK_ERROR_DEVICE_LOST;
    assert(arena.Reset(device) == VK_ERROR_DEVICE_LOST);
    assert(arena.Reset(device) == VK_SUCCESS);
    for (unsigned i = 0; i < 120; ++i) {
        assert(allocate() == VK_SUCCESS);
        assert(arena.Reset(device) == VK_SUCCESS);
    }
    assert(live == 1 && arena.Capacity() == 64 && arena.PeakSets() == 4096);
    const auto previous = resets;
    for (unsigned i = 0; i < 120; ++i) assert(arena.Reset(device) == VK_SUCCESS);
    assert(!live && resets == previous);
    assert(allocate() == VK_SUCCESS && live == 1);
    arena.Destroy(device);
    assert(!live && !arena.PeakSets());

    samplersPerSet = 9;
    assert(arena.Initialize(device, false) == VK_SUCCESS && arena.Capacity() == 4096);
    assert(allocate() == VK_SUCCESS);
    allocateResult = VK_ERROR_OUT_OF_POOL_MEMORY;
    assert(allocate() == VK_ERROR_OUT_OF_POOL_MEMORY && live == 1);
    assert(arena.Reset(device) == VK_SUCCESS);
    arena.Destroy(device);
    assert(!live);
    std::puts("Vulkan frame descriptors: lazy growth, reuse, trim, errors and original pool OK");
}
