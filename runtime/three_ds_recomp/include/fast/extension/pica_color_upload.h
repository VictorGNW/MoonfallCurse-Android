#pragma once

#include "fast/renderer3ds/pica_preparation_queue.h"
#include <cstdint>
#include <span>
#include <vector>

#if defined(__aarch64__) && defined(__ARM_NEON) && defined(__AARCH64EL__)
namespace Oot3d::Renderer {
void DecodeAlignedColorRows(uint8_t format, uint16_t width, uint16_t height,
                            std::span<const uint8_t> bytes, std::span<uint8_t> output) noexcept;
}

namespace Fast::Extension {
// Both spans stay owned by the caller until Complete. Each worker gets
// independent full Morton tile rows and writes directly to its final range.
inline bool AppendColorMip(uint8_t format, uint16_t width, uint16_t height,
                           std::span<const uint8_t> bytes, std::vector<uint8_t>& pixels,
                           Renderer3ds::PicaPreparationQueue* queue, uint64_t* splits = nullptr) {
    if (format > 4 || !width || !height || ((width | height) & 7U)) return false;
    const size_t count = size_t(width) * height;
    const size_t bpp = format == 0 ? 4 : format == 1 ? 3 : 2;
    if (bytes.size() != count * bpp || count > (pixels.max_size() - pixels.size()) / 4) return false;
    pixels.resize(pixels.size() + count * 4);
    const auto dst = std::span(pixels).last(count * 4);
    using Oot3d::Renderer::DecodeAlignedColorRows;
    if (count >= 256 * 256 && height >= 16 && queue && queue->Threads() &&
        queue->Pending() < queue->Threads()) {
        const uint16_t rows = (height / 2) & ~7U;
        const size_t split = size_t(rows) * width;
        auto task = queue->Submit([=] {
            DecodeAlignedColorRows(format, width, height - rows,
                                   bytes.subspan(split * bpp), dst.subspan(split * 4));
        });
        DecodeAlignedColorRows(format, width, rows, bytes.first(split * bpp), dst.first(split * 4));
        queue->Complete(*task);
        if (splits) ++*splits;
    } else {
        DecodeAlignedColorRows(format, width, height, bytes, dst);
    }
    return true;
}
} // namespace Fast::Extension
#endif
