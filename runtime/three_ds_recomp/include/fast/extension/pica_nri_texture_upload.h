#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace Fast::Extension {

struct PicaNriTextureUploadLayout {
    uint64_t Offset = 0;
    uint32_t RowPitch = 0;
    uint32_t SlicePitch = 0;
    uint64_t RequiredSize = 0;
};

std::optional<PicaNriTextureUploadLayout>
PlanPicaNriTextureUpload(
    uint64_t currentOffset, uint64_t capacity,
    uint32_t width, uint32_t height, uint32_t bytesPerPixel,
    uint32_t rowAlignment, uint32_t sliceAlignment);

bool PackPicaNriTextureUpload(
    std::span<const uint8_t> pixels,
    uint32_t width, uint32_t height, uint32_t bytesPerPixel,
    const PicaNriTextureUploadLayout& layout,
    std::span<uint8_t> destination);

struct PicaNriMipUpload {
    PicaNriTextureUploadLayout Layout;
    std::span<const uint8_t> Pixels;
    uint32_t Width, Height;
};

// RGBA8 mip chains can be a single blob or a base plus a separate tail.
// Only consume the output when the whole chain fits an existing buffer.
bool PlanPicaNriMipChain(std::span<PicaNriMipUpload> levels, uint32_t width, uint32_t height,
                         std::span<const uint8_t> base, std::span<const uint8_t> tail, uint64_t used, uint64_t capacity,
                         uint32_t rowAlignment, uint32_t sliceAlignment);

} // namespace Fast::Extension
