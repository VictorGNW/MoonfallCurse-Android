#pragma once

#include <array>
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

// Scope is one uninterrupted native graphics pipeline. A miss rebinds
// the complete contiguous run. Never retain a borrowed vertex span.
struct NativeGeometryBindings {
    std::array<WorldStream, 16> Slots{};
    uint32_t Valid = 0;
    uint64_t Index = 0;
    bool Indexed = false;

    void Reset() { Valid = 0; Indexed = false; }
    bool Update(std::span<const WorldStream> run) {
        bool changed = false;
        for (const auto& stream : run) {
            const auto bit = 1u << stream.Binding;
            auto& slot = Slots[stream.Binding];
            if (!(Valid & bit) || slot.Offset != stream.Offset || slot.Stride != stream.Stride) {
                changed = true;
                slot = stream;
                Valid |= bit;
            }
        }
        return changed;
    }
    bool UpdateIndex(uint64_t offset) {
        if (Indexed && Index == offset) return false;
        Index = offset;
        Indexed = true;
        return true;
    }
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
