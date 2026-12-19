#include "fast/extension/nri_pica_texture_upload_pass.h"

#ifdef ENABLE_OOT3D_VULKAN

#include "fast/extension/nri_interop_context.h"
#include "fast/extension/pica_nri_texture_upload.h"
#include "fast/extension/resource_state_tracker.h"

#ifdef ENABLE_OOT3D_NRI
#include "nri_interop_internal.h"

#include <NRI.h>
#include <Extensions/NRIHelper.h>
#endif

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <map>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace Fast::Extension {
namespace {

constexpr uint32_t kFrameSlots = 2U;
constexpr uint32_t kBytesPerPixel = 4U;
// The largest nonCoherentAtomSize Vulkan permits; flushed ranges and buffer
// capacities are multiples of it.
constexpr uint64_t kFlushAtom = 256U;

} // namespace

struct NriPicaTextureUploadPass::Impl {
    NriInteropContext* Interop = nullptr;
    std::map<std::pair<uintptr_t, uint32_t>, ResourceState>
        TextureMipStates;
    uint64_t Capacity = 0;
    uint32_t RowAlignment = 1;
    uint32_t SliceAlignment = 1;
    uint64_t LastUploadedBytes = 0;
    bool BatchMips = true;
    std::string Reason = "NRI PICA texture upload is not initialized";
#ifdef ENABLE_OOT3D_NRI
    nri::CoreInterface* Core = nullptr;
    nri::Device* Device = nullptr;
    struct UploadBuffer {
        nri::Buffer* Buffer = nullptr;
        uint8_t* Mapped = nullptr;
        uint64_t Capacity = 0;
        uint64_t Used = 0;
    };
    struct FrameUpload {
        uint64_t FrameId = std::numeric_limits<uint64_t>::max();
        std::vector<UploadBuffer> Buffers;
        unsigned QuietFrames = 0;
    };
    std::array<FrameUpload, kFrameSlots> Frames{};

    bool CreateUploadBuffer(uint64_t capacity, UploadBuffer& upload) {
        if (Core == nullptr || Device == nullptr || capacity == 0U ||
            capacity > std::numeric_limits<size_t>::max() - kFlushAtom)
            return false;
        capacity = (capacity + kFlushAtom - 1U) / kFlushAtom * kFlushAtom;
        nri::BufferDesc bufferDesc{};
        bufferDesc.size = capacity;
        if (Core->CreateCommittedBuffer(
                *Device, nri::MemoryLocation::HOST_UPLOAD, 0.0F,
                bufferDesc, upload.Buffer) != nri::Result::SUCCESS)
            return false;
        upload.Mapped = static_cast<uint8_t*>(
            Core->MapBuffer(*upload.Buffer, 0, capacity));
        if (upload.Mapped == nullptr) {
            Core->DestroyBuffer(upload.Buffer);
            upload.Buffer = nullptr;
            return false;
        }
        upload.Capacity = capacity;
        return true;
    }

    // The mapping is persistent, so host writes reach the GPU copy only after
    // a flush when NRI placed the buffer in non-coherent memory. NRI's Unmap
    // flushes the last mapped range there and does nothing on coherent memory.
    void Publish(UploadBuffer& upload, uint64_t begin, uint64_t end) {
        begin = begin / kFlushAtom * kFlushAtom;
        end = std::min(upload.Capacity,
                       (end + kFlushAtom - 1U) / kFlushAtom * kFlushAtom);
        Core->MapBuffer(*upload.Buffer, begin, end - begin);
        Core->UnmapBuffer(*upload.Buffer);
    }

    void DestroyUploadBuffer(UploadBuffer& upload) {
        if (Core != nullptr && upload.Buffer != nullptr) {
            if (upload.Mapped != nullptr)
                Core->UnmapBuffer(*upload.Buffer);
            Core->DestroyBuffer(upload.Buffer);
        }
        upload = {};
    }

    void BeginFrame(FrameUpload& frame, uint64_t frameId) {
        frame.FrameId = frameId;
        if (frame.Buffers.size() > 2U) {
            const auto largest = std::max_element(
                frame.Buffers.begin() + 1, frame.Buffers.end(),
                [](const UploadBuffer& left, const UploadBuffer& right) {
                    return left.Capacity < right.Capacity;
                });
            if (largest != frame.Buffers.begin() + 1)
                std::iter_swap(frame.Buffers.begin() + 1, largest);
            for (size_t index = 2U; index < frame.Buffers.size(); ++index)
                DestroyUploadBuffer(frame.Buffers[index]);
            frame.Buffers.resize(2U);
        }
        for (auto& upload : frame.Buffers)
            upload.Used = 0U;
    }
#endif
};

NriPicaTextureUploadPass::NriPicaTextureUploadPass()
    : mImpl(std::make_unique<Impl>()) {}

NriPicaTextureUploadPass::~NriPicaTextureUploadPass() {
    Shutdown();
}

bool NriPicaTextureUploadPass::Initialize(
    NriInteropContext& interop, uint64_t bytesPerFrame) {
    Shutdown();
    mImpl->Interop = &interop;
    mImpl->Capacity = bytesPerFrame;
    const char* batch = std::getenv("TRIAEVUM_NRI_MIP_BATCH");
    mImpl->BatchMips = !batch || std::string_view(batch) != "0";
    if (const char* enabled =
            std::getenv("OOT3D_GRAPHICS_NRI_PICA_TEXTURE_UPLOADS");
        enabled != nullptr && std::string_view(enabled) == "0") {
        mImpl->Reason =
            "NRI PICA texture uploads disabled by environment";
        return false;
    }
    if (!interop.Available()) {
        mImpl->Reason = interop.UnavailableReason();
        return false;
    }
    if (bytesPerFrame == 0U) {
        mImpl->Reason = "NRI PICA texture upload arena is empty";
        return false;
    }
#ifndef ENABLE_OOT3D_NRI
    mImpl->Reason = "NRI PICA texture uploads were not compiled";
    return false;
#else
    mImpl->Core = NriInteropAccess::Core(interop);
    mImpl->Device = NriInteropAccess::Device(interop);
    if (mImpl->Core == nullptr || mImpl->Device == nullptr) {
        mImpl->Reason = "NRI PICA texture upload device is unavailable";
        return false;
    }
    const auto& deviceDesc = mImpl->Core->GetDeviceDesc(*mImpl->Device);
    mImpl->RowAlignment = std::max(
        1U, deviceDesc.memoryAlignment.uploadBufferTextureRow);
    mImpl->SliceAlignment = std::max(
        1U, deviceDesc.memoryAlignment.uploadBufferTextureSlice);

    for (auto& frame : mImpl->Frames) {
        frame.Buffers.emplace_back();
        if (!mImpl->CreateUploadBuffer(
                bytesPerFrame, frame.Buffers.back())) {
            mImpl->Reason =
                "NRI PICA texture upload buffer creation failed";
            Shutdown();
            mImpl->Reason =
                "NRI PICA texture upload buffer creation failed";
            return false;
        }
    }
    mImpl->Reason.clear();
    return true;
#endif
}

bool NriPicaTextureUploadPass::Execute(
    const NriPicaTextureUploadDesc& desc) {
    mImpl->LastUploadedBytes = 0;
#ifndef ENABLE_OOT3D_NRI
    (void)desc;
    return false;
#else
    if (!Available() || desc.Image == VK_NULL_HANDLE ||
        desc.Format == VK_FORMAT_UNDEFINED || desc.Width == 0U ||
        desc.Height == 0U || desc.MipLevels == 0U ||
        desc.MipLevel >= desc.MipLevels)
        return false;
    const uint32_t rows = desc.RowCount != 0U ? desc.RowCount : desc.Height;
    if (desc.RowOffset > desc.Height || rows > desc.Height - desc.RowOffset)
        return false;
    const uint64_t pixelCount =
        static_cast<uint64_t>(desc.Width) * rows;
    if (pixelCount >
            std::numeric_limits<uint64_t>::max() / kBytesPerPixel ||
        pixelCount * kBytesPerPixel != desc.Pixels.size())
        return false;

    const uint32_t slot = desc.FrameIndex % kFrameSlots;
    auto& frame = mImpl->Frames[slot];
    if (frame.Buffers.empty())
        return false;
    if (frame.FrameId != desc.FrameId)
        mImpl->BeginFrame(frame, desc.FrameId);

    Impl::UploadBuffer* upload = nullptr;
    std::optional<PicaNriTextureUploadLayout> layout;
    for (auto& candidate : frame.Buffers) {
        const auto candidateLayout = PlanPicaNriTextureUpload(
            candidate.Used, candidate.Capacity, desc.Width, rows,
            kBytesPerPixel, mImpl->RowAlignment, mImpl->SliceAlignment);
        if (candidateLayout.has_value()) {
            upload = &candidate;
            layout = candidateLayout;
            break;
        }
    }
    if (upload == nullptr) {
        const auto required = PlanPicaNriTextureUpload(
            0U, std::numeric_limits<uint64_t>::max(),
            desc.Width, rows, kBytesPerPixel,
            mImpl->RowAlignment, mImpl->SliceAlignment);
        if (!required.has_value())
            return false;
        const uint64_t capacity =
            std::max(mImpl->Capacity, required->RequiredSize);
        frame.Buffers.emplace_back();
        if (!mImpl->CreateUploadBuffer(
                capacity, frame.Buffers.back())) {
            frame.Buffers.pop_back();
            return false;
        }
        upload = &frame.Buffers.back();
        layout = PlanPicaNriTextureUpload(
            0U, upload->Capacity, desc.Width, rows,
            kBytesPerPixel, mImpl->RowAlignment, mImpl->SliceAlignment);
        if (!layout.has_value())
            return false;
    }
    if (!PackPicaNriTextureUpload(
            desc.Pixels, desc.Width, rows, kBytesPerPixel,
            *layout, std::span<uint8_t>(
                         upload->Mapped,
                         static_cast<size_t>(upload->Capacity))))
        return false;
    mImpl->Publish(*upload, layout->Offset, layout->RequiredSize);

    nri::CommandBuffer* command = NriInteropAccess::CommandBuffer(
        *mImpl->Interop, desc.FrameIndex);
    if (command == nullptr ||
        !mImpl->Interop->WrapTexture(
            desc.Image, desc.Format, VK_IMAGE_TYPE_2D,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                VK_IMAGE_USAGE_SAMPLED_BIT,
            desc.Width << desc.MipLevel,
            desc.Height << desc.MipLevel, desc.MipLevels))
        return false;
    nri::Texture* texture =
        NriInteropAccess::Texture(*mImpl->Interop, desc.Image);
    if (texture == nullptr)
        return false;

    const uintptr_t textureKey = reinterpret_cast<uintptr_t>(desc.Image);
    const auto stateKey = std::pair{textureKey, desc.MipLevel};
    auto& state = mImpl->TextureMipStates[stateKey];
    const ResourceState before = state;
    const ResourceTransition writable{
        textureKey, before, {ResourceAccess::TransferWrite, 0}};
    if (!NriInteropAccess::CmdTextureBarrier(
            *mImpl->Interop, desc.FrameIndex, desc.Image, writable,
            desc.MipLevel, 1U))
        return false;
    state = writable.After;

    nri::TextureRegionDesc region{};
    region.width = static_cast<nri::Dim_t>(desc.Width);
    region.y = static_cast<nri::Dim_t>(desc.RowOffset);
    region.height = static_cast<nri::Dim_t>(rows);
    region.depth = 1;
    region.mipOffset = static_cast<nri::Dim_t>(desc.MipLevel);
    region.planes = nri::PlaneBits::COLOR;
    const nri::TextureDataLayoutDesc source{
        layout->Offset, layout->RowPitch, layout->SlicePitch};
    mImpl->Core->CmdUploadBufferToTexture(
        *command, *texture, region, *upload->Buffer, source);

    const ResourceTransition readable{
        textureKey, writable.After, {ResourceAccess::ShaderRead, 0}};
    if (!NriInteropAccess::CmdTextureBarrier(
            *mImpl->Interop, desc.FrameIndex, desc.Image, readable,
            desc.MipLevel, 1U))
        return false;
    state = readable.After;
    upload->Used = layout->RequiredSize;
    if (upload != &frame.Buffers.front()) frame.QuietFrames = 0;
    mImpl->LastUploadedBytes = desc.Pixels.size();
    return true;
#endif
}

bool NriPicaTextureUploadPass::ExecuteMipChain(const NriPicaTextureUploadDesc& desc, std::span<const uint8_t> tail) {
    mImpl->LastUploadedBytes = 0;
#ifndef ENABLE_OOT3D_NRI
    (void)desc;
    (void)tail;
    return false;
#else
    if (!mImpl->BatchMips || !Available() || !desc.Image || desc.Format == VK_FORMAT_UNDEFINED || desc.MipLevel ||
        desc.RowOffset || desc.RowCount || desc.MipLevels < 2 || desc.MipLevels > 32 ||
        desc.Width > std::numeric_limits<nri::Dim_t>::max() || desc.Height > std::numeric_limits<nri::Dim_t>::max())
        return false;
    const auto key = reinterpret_cast<uintptr_t>(desc.Image);
    auto& states = mImpl->TextureMipStates;
    const auto existing = states.lower_bound({ key, 0U });
    if (existing != states.end() && existing->first.first == key)
        return false;

    auto& frame = mImpl->Frames[desc.FrameIndex % kFrameSlots];
    if (frame.FrameId != desc.FrameId)
        mImpl->BeginFrame(frame, desc.FrameId);
    std::array<PicaNriMipUpload, 32> storage;
    auto levels = std::span(storage).first(desc.MipLevels);
    for (auto& upload : frame.Buffers) {
        if (!PlanPicaNriMipChain(levels, desc.Width, desc.Height, desc.Pixels, tail, upload.Used, upload.Capacity,
                                 mImpl->RowAlignment, mImpl->SliceAlignment))
            continue;
        auto& interop = *mImpl->Interop;
        auto* command = NriInteropAccess::CommandBuffer(interop, desc.FrameIndex);
        if (!command || !interop.WrapTexture(desc.Image, desc.Format, VK_IMAGE_TYPE_2D,
                                             VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, desc.Width,
                                             desc.Height, desc.MipLevels))
            return false;
        auto* texture = NriInteropAccess::Texture(interop, desc.Image);
        if (!texture)
            return false;
        const std::span destination(upload.Mapped, static_cast<size_t>(upload.Capacity));
        for (const auto& level : levels)
            if (!PackPicaNriTextureUpload(level.Pixels, level.Width, level.Height, kBytesPerPixel, level.Layout,
                                          destination))
                return false;

        const auto end = levels.back().Layout.RequiredSize;
        mImpl->Publish(upload, levels.front().Layout.Offset, end);
        // The regions are disjoint and cannot be sampled before publication.
        const ResourceTransition writable{ key, {}, { ResourceAccess::TransferWrite, 0 } };
        if (!NriInteropAccess::CmdTextureBarrier(interop, desc.FrameIndex, desc.Image, writable, 0, desc.MipLevels))
            return false;
        upload.Used = end;
        if (&upload != &frame.Buffers.front())
            frame.QuietFrames = 0;
        for (uint32_t i = 0; i < desc.MipLevels; ++i) {
            const auto& level = levels[i];
            nri::TextureRegionDesc region{};
            region.width = static_cast<nri::Dim_t>(level.Width);
            region.height = static_cast<nri::Dim_t>(level.Height);
            region.depth = 1;
            region.mipOffset = static_cast<nri::Dim_t>(i);
            region.planes = nri::PlaneBits::COLOR;
            const nri::TextureDataLayoutDesc source{ level.Layout.Offset, level.Layout.RowPitch,
                                                     level.Layout.SlicePitch };
            mImpl->Core->CmdUploadBufferToTexture(*command, *texture, region, *upload.Buffer, source);
        }
        const ResourceTransition readable{ key, writable.After, { ResourceAccess::ShaderRead, 0 } };
        if (!NriInteropAccess::CmdTextureBarrier(interop, desc.FrameIndex, desc.Image, readable, 0, desc.MipLevels))
            throw std::runtime_error("NRI lost the mip chain during upload");
        for (uint32_t i = 0; i < desc.MipLevels; ++i)
            states[{ key, i }] = readable.After;
        mImpl->LastUploadedBytes = desc.Pixels.size() + tail.size();
        return true;
    }
    return false;
#endif
}

void NriPicaTextureUploadPass::ForgetTexture(VkImage image) {
    if (image == VK_NULL_HANDLE)
        return;
    const uintptr_t key = reinterpret_cast<uintptr_t>(image);
    // The ordered key groups every mip of one image contiguously.
    auto& states = mImpl->TextureMipStates;
    auto it = states.lower_bound({ key, 0U });
    while (it != states.end() && it->first.first == key)
        it = states.erase(it);
}

uint64_t NriPicaTextureUploadPass::ReleaseIdleOverflow(uint32_t frameIndex) {
#ifdef ENABLE_OOT3D_NRI
    auto& frame = mImpl->Frames[frameIndex % kFrameSlots];
    if (frame.Buffers.size() <= 1 || ++frame.QuietFrames < 120) return 0;
    uint64_t bytes = 0;
    for (size_t index = 1; index < frame.Buffers.size(); ++index) {
        bytes += frame.Buffers[index].Capacity;
        mImpl->DestroyUploadBuffer(frame.Buffers[index]);
    }
    frame.Buffers.resize(1);
    frame.QuietFrames = 0;
    return bytes;
#else
    (void)frameIndex;
    return 0;
#endif
}

void NriPicaTextureUploadPass::Shutdown() {
    mImpl->TextureMipStates.clear();
#ifdef ENABLE_OOT3D_NRI
    if (mImpl->Core != nullptr) {
        for (auto& frame : mImpl->Frames) {
            for (auto& upload : frame.Buffers)
                mImpl->DestroyUploadBuffer(upload);
        }
    }
#endif
    *mImpl = {};
    mImpl->Reason = "NRI PICA texture upload is not initialized";
}

bool NriPicaTextureUploadPass::Available() const {
#ifdef ENABLE_OOT3D_NRI
    return mImpl->Reason.empty() && mImpl->Interop != nullptr &&
           mImpl->Core != nullptr && mImpl->Device != nullptr &&
           !mImpl->Frames[0].Buffers.empty() &&
           !mImpl->Frames[1].Buffers.empty() &&
           mImpl->Frames[0].Buffers[0].Buffer != nullptr &&
           mImpl->Frames[1].Buffers[0].Buffer != nullptr;
#else
    return false;
#endif
}

uint64_t NriPicaTextureUploadPass::ReservedBytes() const {
    uint64_t total = 0;
#ifdef ENABLE_OOT3D_NRI
    for (const auto& frame : mImpl->Frames)
        for (const auto& upload : frame.Buffers) total += upload.Capacity;
#endif
    return total;
}

uint64_t NriPicaTextureUploadPass::LastUploadedBytes() const {
    return mImpl->LastUploadedBytes;
}

const std::string&
NriPicaTextureUploadPass::UnavailableReason() const {
    return mImpl->Reason;
}

} // namespace Fast::Extension

#endif
