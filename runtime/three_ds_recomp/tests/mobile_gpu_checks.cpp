#include "fast/backends/gpu_copy_image_pool.h"
#include "fast/extension/gpu_profile_plan.h"

#include <cassert>
#include <cstdio>

using namespace Fast;
using namespace Fast::Extension;
using Scope = GpuProfileScope;

int main() {
    GpuProfileFramePlan plan;
    assert(plan.Begin(Scope::Frame));
    assert(!plan.Begin(Scope::Frame));
    assert(!plan.Begin(Scope::Count));
    for (auto pass : {Scope::NativePica, Scope::TextureCapture, Scope::NativePica, Scope::Overlay}) {
        const auto next = plan.QueryCount();
        assert(plan.Begin(pass));
        assert(plan.Query(pass, false) == next && plan.Query(pass, true) == next + 1);
        assert(plan.End(pass));
        assert(!plan.End(pass));
    }
    assert(plan.End(Scope::Frame));
    // Wrap an 8-bit clock. Relative intervals 1..6, 3..7, 8..10 and 5..6.
    const uint64_t ticks[] = {250, 6, 251, 0, 253, 1, 2, 4, 255, 0};
    const auto totals = plan.Measure(ticks, 255);
    assert(totals.Ticks[0] == 12 && totals.Ticks[1] == 7);
    assert(totals.Calls[1] == 2 && totals.Covered == 8 && totals.Overlap == 4);
    assert(!plan.Measure({ticks, 3}, 255).Calls[0]);
    plan.Reset();
    assert(!plan.QueryCount() && !plan.Written(Scope::Frame));
    assert(plan.Begin(Scope::Frame));
    for (unsigned i = 1; i < kGpuProfileIntervals; ++i) {
        assert(plan.Begin(Scope::NativePica));
        assert(plan.End(Scope::NativePica));
    }
    assert(!plan.Begin(Scope::Overlay));
    assert(plan.Dropped() == 1 && plan.QueryCount() == kGpuProfileQueriesPerFrame);
    assert(plan.End(Scope::Frame));
    plan.Reset();
    assert(!plan.Dropped());

    // Exhaust all rectangular writes in this small texture. A reduced base
    // must partition the image exactly, without any holes or double writes.
    constexpr uint32_t width = 9, height = 7;
    unsigned splits = 0;
    for (unsigned x = 0; x < width; ++x)
        for (unsigned y = 0; y < height; ++y)
            for (unsigned w = 1; w <= width - x; ++w)
                for (unsigned h = 1; h <= height - y; ++h) {
                    const GpuCopyCoverRect producer{x, y, w, h};
                    const auto base = GpuCopyBaseRect(width, height, producer);
                    if (base.Width == width && base.Height == height) continue;
                    assert(GpuCopyRectsCoverExactly(width, height, {producer, base}));
                    assert(w * h + base.Width * base.Height == width * height);
                    ++splits;
                }
    assert(splits == 2 * (width + height - 2));
    const auto band = GpuCopyBaseRect(256, 256, {0, 0, 256, 200});
    assert(band.Y == 200 && band.Height == 56 && band.Width == 256);
    std::puts("GPU interval aggregation, clock wrap, overflow and strip coverage: ok");
}
