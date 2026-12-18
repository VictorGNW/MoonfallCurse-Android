#include "vulkan_test_device.h"
#include "fast/backends/pica_mip_transfer.h"
#include <cstring>

using namespace Fast::Renderer3ds;

static void RoundTrip(Gpu& gpu, VkFormat format, uint32_t width, uint32_t height, uint32_t levels,
                      const PicaTransferCapabilities& caps) {
    const auto size = DecodedMipBytes(width, height, levels).value();
    const auto device = gpu.Device;
    auto source = gpu.MakeBuffer(size + 16, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    auto result = gpu.MakeBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto* input = static_cast<uint8_t*>(source.Mapped) + 16;
    for (size_t i = 0; i < size; ++i) input[i] = static_cast<uint8_t>((i * 41) ^ (i >> 5));

    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = levels;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage image{};
    Check(vkCreateImage(device, &info, nullptr, &image));
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, image, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = gpu.Type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory memory{};
    Check(vkAllocateMemory(device, &alloc, nullptr, &memory));
    Check(vkBindImageMemory(device, image, memory, 0));

    VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolInfo.queueFamilyIndex = gpu.Family;
    VkCommandPool pool{};
    Check(vkCreateCommandPool(device, &poolInfo, nullptr, &pool));
    VkCommandBufferAllocateInfo cmdInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmdInfo.commandPool = pool;
    cmdInfo.commandBufferCount = 1;
    VkCommandBuffer cmd{};
    Check(vkAllocateCommandBuffers(device, &cmdInfo, &cmd));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    Check(vkBeginCommandBuffer(cmd, &begin));

    std::vector<VkBufferImageCopy> copies(levels);
    FillMipCopies(copies, 16, width, height);
    RecordMipTransfer(cmd, source.Handle, image, copies, false, caps);
    // Exercise a partial replacement without discarding earlier rows.
    if (height > 1) {
        auto row = copies[0];
        row.imageOffset.y = 1;
        row.imageExtent.height = 1;
        RecordMipTransfer(cmd, source.Handle, image, std::span(&row, 1), true, caps);
    }
    VkImageMemoryBarrier read{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    read.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    read.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    read.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    read.srcQueueFamilyIndex = read.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    read.image = image;
    read.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &read);
    size_t offset = 0;
    for (uint32_t i = 0; i < levels; ++i) {
        VkBufferImageCopy copy{};
        copy.bufferOffset = offset;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        copy.imageExtent = {std::max(1U, width >> i), std::max(1U, height >> i), 1};
        vkCmdCopyImageToBuffer(cmd, image, read.newLayout, result.Handle, 1, &copy);
        offset += copy.imageExtent.width * copy.imageExtent.height * 4U;
    }
    Require(offset == size, "invalid mip chain byte count");
    VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                         1, &host, 0, nullptr, 0, nullptr);
    Check(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    Check(vkQueueSubmit(gpu.Queue, 1, &submit, VK_NULL_HANDLE));
    Check(vkQueueWaitIdle(gpu.Queue));
    if (height > 1) std::memcpy(input + width * 4, input, width * 4);
    Require(std::memcmp(result.Mapped, input, size) == 0, "mip chain differs after transfer");
    std::cout << width << "x" << height << " levels=" << levels << " bytes=" << size << " verified\n";
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyImage(device, image, nullptr);
    vkFreeMemory(device, memory, nullptr);
    gpu.Free(result);
    gpu.Free(source);
}

int main() {
    try {
        Require(!DecodedMipBytes(1, 1, 2) && !DecodedMipBytes(8, 4, 0) &&
                !DecodedMipBytes(0, 8, 1) && !DecodedMipBytes(UINT32_MAX, UINT32_MAX, 1), "invalid chain accepted");
        static_assert(PicaRawCopyWords(0) == 0 && PicaRawCopyWords(4) == 1 &&
                      PicaRawCopyWords(5) == 2 && PicaRawCopyWords(UINT32_MAX) == (1U << 30));
        constexpr auto full = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
        VkPhysicalDeviceLimits limits{};
        limits.maxImageDimension2D = 1024;
        limits.maxComputeWorkGroupCount[0] = 123;
        const auto graphics = PicaTransferCapabilities::From(VK_QUEUE_GRAPHICS_BIT, full, limits);
        Require(!graphics.Compute && !graphics.EncodeR32 &&
                graphics.Readers() == (VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT),
                "graphics-only barrier uses unsupported stages");
        const auto both = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        const auto combined = PicaTransferCapabilities::From(both, full, limits);
        Require(combined.Compute && combined.EncodeR32 && combined.MaxDimension == 1024 &&
                combined.MaxGroupsX == 123 && (combined.Readers() & VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT),
                "lost compute access or device limits");
        for (auto missing : {VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT, VK_FORMAT_FEATURE_TRANSFER_SRC_BIT})
            Require(!PicaTransferCapabilities::From(both, missing, limits).EncodeR32, "partial R32 support accepted");
        Gpu gpu;
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu.Physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu.Physical, &count, families.data());
        const auto caps = PicaTransferCapabilities::From(families.at(gpu.Family).queueFlags, 0, {});
        for (auto format : {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R32_UINT}) {
            RoundTrip(gpu, format, 1, 1, 1, graphics);
            RoundTrip(gpu, format, 63, 17, 6, graphics);
            RoundTrip(gpu, format, 1, 32, 6, caps);
            RoundTrip(gpu, format, 256, 128, 9, caps);
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}
