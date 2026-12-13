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

// Only sampled image views can alias here. Filtering, anisotropy and LOD
// belong to a separate sampler. Never keep the view past the current draw.
template<class Binding>
bool SameNativeSampledImage(const Binding& a, const Binding& b) {
    return a.Image == b.Image && a.Format == b.Format && a.Usage == b.Usage &&
           a.Width == b.Width && a.Height == b.Height && a.MipLevels == b.MipLevels;
}

} // namespace Fast::Renderer3ds
