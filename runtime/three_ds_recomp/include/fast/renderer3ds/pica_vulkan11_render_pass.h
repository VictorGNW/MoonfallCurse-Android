#pragma once

#include <vulkan/vulkan.h>

#include <array>

namespace Fast::Renderer3ds {

inline constexpr std::array<VkSubpassDependency, 2> kPicaRenderPassDependencies{{
    {VK_SUBPASS_EXTERNAL, 0,
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
     VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
     VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
     0},
    {0, VK_SUBPASS_EXTERNAL,
     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
     VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
     0},
}};

struct PicaVulkan11ClearMode {
    bool Color = false;
    bool Depth = false;
    bool Stencil = false;
    bool operator==(const PicaVulkan11ClearMode&) const = default;
};

inline constexpr std::array kPicaVulkan11ClearModes{
    PicaVulkan11ClearMode{true, false, false},
    PicaVulkan11ClearMode{false, true, false},
    PicaVulkan11ClearMode{true, true, false},
    PicaVulkan11ClearMode{false, true, true},
    PicaVulkan11ClearMode{true, true, true},
};

inline VkResult CreateVulkan11PicaRenderPass(VkDevice device, VkFormat depthFormat, VkRenderPass* renderPass,
                                           PicaVulkan11ClearMode clear = {}) {
    // Vary only load operations so all variants share the original framebuffer and pipeline.
    const auto load = [](bool clearAttachment) {
        return clearAttachment ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    };
    const std::array<VkAttachmentDescription, 2> attachments{{
        {0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
         load(clear.Color), VK_ATTACHMENT_STORE_OP_STORE,
         VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
        {0, depthFormat, VK_SAMPLE_COUNT_1_BIT,
         load(clear.Depth), VK_ATTACHMENT_STORE_OP_STORE,
         load(clear.Stencil), VK_ATTACHMENT_STORE_OP_STORE,
         VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
    }};
    const VkAttachmentReference color{0, attachments[0].initialLayout};
    const VkAttachmentReference depth{1, attachments[1].initialLayout};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    subpass.pDepthStencilAttachment = &depth;

    VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = static_cast<uint32_t>(attachments.size());
    info.pAttachments = attachments.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = static_cast<uint32_t>(kPicaRenderPassDependencies.size());
    info.pDependencies = kPicaRenderPassDependencies.data();
    return vkCreateRenderPass(device, &info, nullptr, renderPass);
}

} // namespace Fast::Renderer3ds
