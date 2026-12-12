#pragma once

#include <cstdint>
#include <span>

namespace Fast::Renderer3ds {

// Borrow the current frame's mapped streams. No guest addresses, retained
// pointers or reuse assumptions about skinning and interpolation.
struct WorldStream {
    uint32_t Binding = 0;
    uint64_t Offset = 0;
    uint64_t Size = 0;
    uint32_t Stride = 0;
};

struct NativeWorldGeometry {
    std::span<const WorldStream> Streams;
    uint64_t BufferSize;
    uint64_t IndexOffset;
    uint32_t Count;
    int32_t BaseVertex;
    bool Indexed;

    // Bind consecutive slots together, without writing holes or sorting inputs.
    template<class Bind>
    void ForEachRun(Bind bind) const {
        for (std::size_t first = 0; first < Streams.size();) {
            std::size_t end = first + 1;
            while (end < Streams.size() && Streams[end].Binding == Streams[end - 1].Binding + 1)
                ++end;
            bind(Streams.subspan(first, end - first));
            first = end;
        }
    }

    bool CanEncode() const {
        if (!Count || Streams.empty() || Streams.size() > 16)
            return false;
        uint32_t used = 0;
        for (const auto& stream : Streams) {
            if (stream.Binding >= 16 || (used & (1U << stream.Binding)) || !stream.Stride || !stream.Size ||
                stream.Offset > BufferSize || stream.Size > BufferSize - stream.Offset)
                return false;
            used |= 1U << stream.Binding;
        }
        return !Indexed || (!(IndexOffset & 1) && IndexOffset <= BufferSize &&
                            Count <= (BufferSize - IndexOffset) / sizeof(uint16_t));
    }
};
} // namespace Fast::Renderer3ds
