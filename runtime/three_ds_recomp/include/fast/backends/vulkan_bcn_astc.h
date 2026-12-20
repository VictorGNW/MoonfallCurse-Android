#pragma once

#include <vulkan/vulkan.h>

#include <array>

namespace Fast::BcnAstc {

enum class Encoder { None, Float16, Float32 };

inline constexpr bool Sampleable(VkFormatFeatureFlags features) {
    constexpr auto required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    return (features & required) == required;
}

inline Encoder SelectEncoder(bool requested, bool modern, bool compute, VkDriverId driver,
                             const VkPhysicalDeviceFeatures& core, const VkPhysicalDeviceVulkan12Features& v12,
                             VkFormatFeatureFlags format) {
    if (!requested || !modern || !compute || !core.textureCompressionASTC_LDR || !v12.shaderInt8 ||
        !Sampleable(format))
        return Encoder::None;
    if (v12.shaderFloat16) return Encoder::Float16;
    return driver == VK_DRIVER_ID_MESA_PANVK ? Encoder::Float32 : Encoder::None;
}

inline constexpr std::array<VkDescriptorSetLayoutBinding, 2> kBindings{{
    {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
}};

inline constexpr bool CanPush(bool panvkDescriptors, Encoder encoder, bool extension, uint32_t maxDescriptors) {
    return panvkDescriptors && encoder != Encoder::None && extension && maxDescriptors >= kBindings.size();
}

// Push both slices on every dispatch, including the first mip of a new
// texture. The ordinary path still uses one immutable set per mip.
inline void Bind(VkDevice device, VkCommandBuffer command, VkPipelineLayout layout,
                 PFN_vkCmdPushDescriptorSetKHR push, VkDescriptorSet set,
                 const VkDescriptorBufferInfo& input, const VkDescriptorBufferInfo& output) {
    const VkDescriptorBufferInfo* buffers[] = {&input, &output};
    std::array<VkWriteDescriptorSet, kBindings.size()> writes{};
    for (uint32_t binding = 0; binding < writes.size(); ++binding) {
        auto& write = writes[binding];
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.dstBinding = kBindings[binding].binding;
        write.descriptorCount = 1;
        write.descriptorType = kBindings[binding].descriptorType;
        write.pBufferInfo = buffers[binding];
    }
    if (push) {
        push(command, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, static_cast<uint32_t>(writes.size()), writes.data());
    } else {
        vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
    }
}

} // namespace Fast::BcnAstc
