#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Fast::Renderer3ds {

// The caller establishes pipeline, command buffer and scope continuity.
// Treat inactive state as unknown so re-enabling it always emits a command.
struct NativeDynamicState {
    std::array<float, 4> Blend{};
    uint8_t Stencil = 0, Rate = 0;
    bool HasBlend = false, HasStencil = false, HasRate = false;

    struct Changes {
        bool Blend, Stencil, Rate;
    };

    Changes Update(bool continuous, bool blend, const std::array<float, 4>& color,
                   bool stencil, uint8_t reference, bool dynamicRate, uint8_t rate) {
        const Changes changed{
            blend && (!continuous || !HasBlend || std::memcmp(Blend.data(), color.data(), 4 * sizeof(float))),
            stencil && (!continuous || !HasStencil || Stencil != reference),
            dynamicRate && (!continuous || !HasRate || Rate != rate)};
        if (changed.Blend) Blend = color;
        Stencil = reference;
        Rate = rate;
        HasBlend = blend;
        HasStencil = stencil;
        HasRate = dynamicRate;
        return changed;
    }
};

enum class NativeSetScope { Reset, SamePipeline, SharedLayout };

// Two immutable sets in the current recording scope. A/B/A needs a bind
// but no update. The caller invalidates continuity on any layout, pool,
// command buffer, rendering scope or frame change.
template <class Resource, class Set, size_t N> struct NativeSetHistory {
    using Key = std::array<Resource, N>;
    struct Entry {
        Key Resources{};
        Set Handle{};
    };
    std::array<Entry, 2> Entries{};
    unsigned Current = 0;
    struct Result {
        Set Handle;
        bool Write, Bind;
    };

    Result Select(NativeSetScope scope, const Key& key, Set unused, bool allowRebind = true) {
        const bool pipelineChanged = scope == NativeSetScope::SharedLayout;
        if (scope == NativeSetScope::Reset || (pipelineChanged && !allowRebind)) {
            Entries[0].Handle = {};
            Entries[1].Handle = {};
        } else if (Entries[Current].Handle && Entries[Current].Resources == key) {
            return { Entries[Current].Handle, false, pipelineChanged };
        }
        Current ^= 1U;
        auto& next = Entries[Current];
        if (allowRebind && next.Handle && next.Resources == key)
            return { next.Handle, false, true };
        next = { key, unused };
        return { unused, true, true };
    }
};

// Only sampled image views can alias here. Filtering, anisotropy and LOD
// belong to a separate sampler. Never keep the view past the current draw.
template<class Binding>
bool SameNativeSampledImage(const Binding& a, const Binding& b) {
    return a.Image == b.Image && a.Format == b.Format && a.Usage == b.Usage &&
           a.Width == b.Width && a.Height == b.Height && a.MipLevels == b.MipLevels;
}

} // namespace Fast::Renderer3ds
