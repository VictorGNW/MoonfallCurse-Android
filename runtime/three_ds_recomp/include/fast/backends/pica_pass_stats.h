#pragma once

#include <array>
#include <cstdint>
#include <cstddef>

namespace Fast {
enum class PicaPassEnd : uint8_t { Upload, Copy, Attachment, Shadow, Display, Frame, Other, Count };

// Per-renderer telemetry only. No pointer to a retired target, and no
// inference about whether a particular dependency may be omitted.
template <class Key> struct PicaPassStats {
    struct Counts {
        uint64_t Ends = 0, Reopens = 0;
    };
    std::array<Counts, static_cast<size_t>(PicaPassEnd::Count)> Reasons{};
    Key Previous{};
    PicaPassEnd Reason = PicaPassEnd::Count;
    uint8_t Layout = 0;
    uint64_t Frame = 0;

    void End(PicaPassEnd reason, const Key& target, uint8_t layout, uint64_t frame) {
        ++Reasons[static_cast<size_t>(reason)].Ends;
        Reason = reason;
        Previous = target;
        Layout = layout;
        Frame = frame;
    }

    void Begin(const Key& target, uint8_t layout, uint64_t frame) {
        if (Reason != PicaPassEnd::Count && Frame == frame && Layout == layout && Previous == target)
            ++Reasons[static_cast<size_t>(Reason)].Reopens;
        Reason = PicaPassEnd::Count;
    }
};
} // namespace Fast
