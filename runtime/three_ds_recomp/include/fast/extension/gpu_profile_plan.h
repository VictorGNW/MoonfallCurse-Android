#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Fast::Extension {

enum class GpuProfileScope : uint8_t {
    Frame = 0,
    NativePica,
    ToonRaster,
    Grass,
    AmbientOcclusion,
    DepthPreparation,
    Reflection,
    MotionVectors,
    SceneComposite,
    AntiAliasing,
    Upscaler,
    DisplayTransfer,
    Scanout,
    Overlay,
    GlobalIllumination,
    GrassCompaction,
    GrassBlades,
    GrassShadows,
    GrassLighting,
    GrassCards,
    TextureCapture,
    TextureDerive,
    NativeReplay,
    VisualReplay,
    Count,
};

inline constexpr size_t kGpuProfileScopeCount =
    static_cast<size_t>(GpuProfileScope::Count);
// Compact pairs in recording order. The first pair belongs to the frame.
inline constexpr uint32_t kGpuProfileIntervals = 256;
inline constexpr uint32_t kGpuProfileQueriesPerFrame = 2 * kGpuProfileIntervals;

struct GpuProfileTotals {
    std::array<uint64_t, kGpuProfileScopeCount> Ticks{};
    std::array<uint32_t, kGpuProfileScopeCount> Calls{};
    uint64_t Covered = 0;
    uint64_t Overlap = 0;
};

class GpuProfileFramePlan {
  public:
    bool Begin(GpuProfileScope scope);
    bool End(GpuProfileScope scope);
    void Reset();

    [[nodiscard]] bool Open(GpuProfileScope scope) const;
    [[nodiscard]] bool Written(GpuProfileScope scope) const;
    [[nodiscard]] uint32_t Query(GpuProfileScope scope, bool end) const {
        return 2 * (mLast[static_cast<size_t>(scope)] - 1U) + uint32_t(end);
    }
    [[nodiscard]] uint32_t QueryCount() const { return mCount * 2; }
    [[nodiscard]] uint32_t Dropped() const { return mDropped; }
    [[nodiscard]] GpuProfileTotals Measure(std::span<const uint64_t> timestamps, uint64_t mask) const;

  private:
    std::array<bool, kGpuProfileScopeCount> mOpen{};
    std::array<uint32_t, kGpuProfileScopeCount> mLast{}; // one-based
    std::array<GpuProfileScope, kGpuProfileIntervals> mScopes{};
    uint32_t mCount = 0;
    uint32_t mDropped = 0;
};

} // namespace Fast::Extension
