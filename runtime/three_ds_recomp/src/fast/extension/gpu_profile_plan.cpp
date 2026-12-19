#include "fast/extension/gpu_profile_plan.h"

#include <algorithm>
#include <utility>

namespace Fast::Extension {

bool GpuProfileFramePlan::Begin(GpuProfileScope scope) {
    const auto index = static_cast<size_t>(scope);
    if (index >= kGpuProfileScopeCount || mOpen[index] ||
        (scope == GpuProfileScope::Frame && mCount != 0)) return false;
    if (mCount == mScopes.size()) {
        ++mDropped;
        return false;
    }
    mOpen[index] = true;
    mScopes[mCount++] = scope;
    mLast[index] = mCount;
    return true;
}

bool GpuProfileFramePlan::End(GpuProfileScope scope) {
    if (!Open(scope)) return false;
    mOpen[static_cast<size_t>(scope)] = false;
    return true;
}

void GpuProfileFramePlan::Reset() {
    mOpen.fill(false);
    mLast.fill(0);
    mCount = mDropped = 0;
}

bool GpuProfileFramePlan::Open(GpuProfileScope scope) const {
    const auto index = static_cast<size_t>(scope);
    return index < kGpuProfileScopeCount && mOpen[index];
}

bool GpuProfileFramePlan::Written(GpuProfileScope scope) const {
    const auto index = static_cast<size_t>(scope);
    return index < kGpuProfileScopeCount && mLast[index] && !mOpen[index];
}

GpuProfileTotals GpuProfileFramePlan::Measure(std::span<const uint64_t> ticks, uint64_t mask) const {
    GpuProfileTotals totals;
    if (ticks.size() < QueryCount() || !Written(GpuProfileScope::Frame)) return totals;
    const auto duration = (ticks[1] - ticks[0]) & mask;
    totals.Ticks[0] = duration;
    totals.Calls[0] = 1;
    // TOP/BOTTOM timestamps can overlap even for consecutive render passes.
    // Aggregate inclusive pass durations, but count each covered tick only once.
    std::array<std::pair<uint64_t, uint64_t>, kGpuProfileIntervals> ranges;
    size_t count = 0;
    for (uint32_t i = 1; i < mCount; ++i) {
        const auto start = (ticks[2*i] - ticks[0]) & mask;
        const auto end = (ticks[2*i+1] - ticks[0]) & mask;
        if (end < start || end > duration || Open(mScopes[i])) continue;
        const auto index = static_cast<size_t>(mScopes[i]);
        totals.Ticks[index] += end - start;
        ++totals.Calls[index];
        // Replay envelopes contain the individual passes already counted in coverage.
        if (mScopes[i] == GpuProfileScope::NativeReplay || mScopes[i] == GpuProfileScope::VisualReplay)
            continue;
        ranges[count++] = {start, end};
    }
    std::sort(ranges.begin(), ranges.begin() + count);
    uint64_t last = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto [start, end] = ranges[i];
        const auto unique = end - std::clamp(last, start, end);
        totals.Covered += unique;
        totals.Overlap += end - start - unique;
        last = std::max(last, end);
    }
    return totals;
}

} // namespace Fast::Extension
