#include "fast/renderer3ds/pica_nri_upload.h"

#include <cstring>
#include <limits>

namespace Fast::Renderer3ds {

bool CopyPicaNriUploadRanges(
    std::span<const uint8_t> source,
    std::span<uint8_t> destination,
    std::span<const PicaNriUploadRange> ranges,
    uint64_t* copiedBytes) {
    uint64_t total = 0;
    for (const auto& range : ranges) {
        if (range.Size == 0 ||
            range.Offset > source.size() ||
            range.Size > source.size() - range.Offset ||
            range.Offset > destination.size() ||
            range.Size > destination.size() - range.Offset ||
            range.Size > std::numeric_limits<uint64_t>::max() - total) {
            if (copiedBytes != nullptr) *copiedBytes = 0;
            return false;
        }
        total += range.Size;
    }
    // Inactive uniforms often bind another live range. Count and copy
    // identical slices once, after validating the complete transaction.
    for (size_t i = 0; i < ranges.size(); ++i) {
        const auto& range = ranges[i];
        bool covered = false;
        for (const auto& previous : ranges.first(i)) {
            if (range.Offset >= previous.Offset && range.Offset + range.Size <= previous.Offset + previous.Size) {
                covered = true;
                break;
            }
        }
        if (covered) {
            total -= range.Size;
            continue;
        }
        std::memcpy(destination.data() + range.Offset,
                    source.data() + range.Offset,
                    static_cast<size_t>(range.Size));
    }
    if (copiedBytes != nullptr) *copiedBytes = total;
    return true;
}

} // namespace Fast::Renderer3ds
