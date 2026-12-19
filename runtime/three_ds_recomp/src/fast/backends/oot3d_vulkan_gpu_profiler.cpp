#include "fast/backends/oot3d_vulkan_gpu_profiler.h"

#ifdef ENABLE_OOT3D_VULKAN

#include "fast/extension/grass_stage_profile.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace Fast {

namespace {

void StoreTiming(Oot3dVulkanGpuTimings& timings,
                 Extension::GpuProfileScope scope, double milliseconds) {
    switch (scope) {
        case Extension::GpuProfileScope::Frame:
            timings.FrameMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::NativePica:
            timings.NativePicaMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::ToonRaster:
            timings.ToonRasterMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::Grass:
            timings.GrassMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::AmbientOcclusion:
            timings.AmbientOcclusionMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::DepthPreparation:
            timings.DepthPreparationMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::Reflection:
            timings.ReflectionMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::MotionVectors:
            timings.MotionVectorsMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::SceneComposite:
            timings.SceneCompositeMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::AntiAliasing:
            timings.AntiAliasingMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::Upscaler:
            timings.UpscalerMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::DisplayTransfer:
            timings.DisplayTransferMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::Scanout:
            timings.ScanoutMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::Overlay:
            timings.OverlayMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GlobalIllumination:
            timings.GlobalIlluminationMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GrassCompaction:
            timings.GrassCompactionMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GrassBlades:
            timings.GrassBladesMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GrassShadows:
            timings.GrassShadowsMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GrassLighting:
            timings.GrassLightingMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::GrassCards:
            timings.GrassCardsMilliseconds = milliseconds;
            break;
        case Extension::GpuProfileScope::TextureCapture:
        case Extension::GpuProfileScope::TextureDerive:
        case Extension::GpuProfileScope::NativeReplay:
        case Extension::GpuProfileScope::VisualReplay:
        case Extension::GpuProfileScope::Count:
            break;
    }
}

constexpr std::array<const char*, Extension::kGpuProfileScopeCount> kScopeBeginLabels{ "frame",
                                                                                   "native_pica",
                                                                                   "toon_raster",
                                                                                   "grass",
                                                                                   "ambient_occlusion",
                                                                                   "depth_preparation",
                                                                                   "reflection",
                                                                                   "motion_vectors",
                                                                                   "scene_composite",
                                                                                   "anti_aliasing",
                                                                                   "upscaler",
                                                                                   "display_transfer",
                                                                                   "scanout",
                                                                                   "overlay",
                                                                                   "global_illumination",
                                                                                   "grass_compaction",
                                                                                   "grass_blades",
                                                                                   "grass_shadows",
                                                                                   "grass_lighting",
                                                                                   "grass_cards", "texture_capture", "texture_derive",
                "native_replay", "visual_replay" };
constexpr std::array<const char*, Extension::kGpuProfileScopeCount> kScopeEndLabels{ "after frame",
                                                                                 "after native_pica",
                                                                                 "after toon_raster",
                                                                                 "after grass",
                                                                                 "after ambient_occlusion",
                                                                                 "after depth_preparation",
                                                                                 "after reflection",
                                                                                 "after motion_vectors",
                                                                                 "after scene_composite",
                                                                                 "after anti_aliasing",
                                                                                 "after upscaler",
                                                                                 "after display_transfer",
                                                                                 "after scanout",
                                                                                 "after overlay",
                                                                                 "after global_illumination",
                                                                                 "after grass_compaction",
                                                                                 "after grass_blades",
                                                                                 "after grass_shadows",
                                                                                 "after grass_lighting",
                                                                                 "after grass_cards", "after texture_capture", "after texture_derive",
                "after native_replay", "after visual_replay" };

bool EnvironmentFlag(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr && std::string_view(value) == "1";
}

} // namespace

void Oot3dVulkanGpuProfiler::Initialize(
    VkPhysicalDevice physicalDevice, VkDevice device,
    uint32_t queueFamily, bool detailed, bool allowFrameTiming) {
    Shutdown();
    // Either developer trace enables the timestamps by itself.
    const bool timeline = EnvironmentFlag("TRIAEVUM_GPU_TIMELINE");
    mGapTrace = EnvironmentFlag("TRIAEVUM_GPU_GAP_TRACE");
    mDetailed = detailed || timeline || mGapTrace || Extension::GrassStageProfileEnabled() ||
                Renderer3ds::PicaReplayProfilingEnabled();
    if (!(mDetailed || allowFrameTiming) ||
        physicalDevice == VK_NULL_HANDLE || device == VK_NULL_HANDLE) {
        return;
    }

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physicalDevice, &properties);
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(
        physicalDevice, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(
        physicalDevice, &count, families.data());
    if (queueFamily >= families.size() ||
        families[queueFamily].timestampValidBits == 0U ||
        properties.limits.timestampPeriod <= 0.0F) {
        return;
    }

    VkQueryPoolCreateInfo info{
        VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount =
        kFramesInFlight * Extension::kGpuProfileQueriesPerFrame;
    if (vkCreateQueryPool(
            device, &info, nullptr, &mPool) != VK_SUCCESS) {
        mPool = VK_NULL_HANDLE;
        return;
    }
    mDevice = device;
    const auto validBits = families[queueFamily].timestampValidBits;
    mTimestampMask = validBits < 64U ? (uint64_t{1} << validBits) - 1U : UINT64_MAX;
    mNanosecondsPerTick = properties.limits.timestampPeriod;
    if (timeline) {
        VkQueryPoolCreateInfo timelineInfo{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        timelineInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
        timelineInfo.queryCount = kFramesInFlight * kTimelineMarksPerFrame;
        if (vkCreateQueryPool(device, &timelineInfo, nullptr, &mTimelinePool) != VK_SUCCESS)
            mTimelinePool = VK_NULL_HANDLE;
    }
}

void Oot3dVulkanGpuProfiler::Mark(
    uint32_t slot, const char* label, VkCommandBuffer commandBuffer) {
    WriteMark(slot, {label, false}, commandBuffer);
}

void Oot3dVulkanGpuProfiler::MarkCompleted(
    uint32_t slot, const char* label, VkCommandBuffer commandBuffer) {
    WriteMark(slot, {label, true}, commandBuffer);
}

void Oot3dVulkanGpuProfiler::MarkNamed(
    uint32_t slot, const std::string& label, VkCommandBuffer commandBuffer) {
    if (mTimelinePool == VK_NULL_HANDLE && mBreadcrumbs == nullptr) {
        return;
    }
    WriteMark(slot, {mTimelineNames.insert(label).first->c_str(), false}, commandBuffer);
}

void Oot3dVulkanGpuProfiler::WriteMark(
    uint32_t slot, TimelineMark mark, VkCommandBuffer commandBuffer) {
    if (mBreadcrumbs != nullptr && commandBuffer != VK_NULL_HANDLE && mark.Label != nullptr) {
        mBreadcrumbs->Record(commandBuffer, mark.Label);
    }
    if (mTimelinePool == VK_NULL_HANDLE || slot >= kFramesInFlight ||
        commandBuffer == VK_NULL_HANDLE || mark.Label == nullptr) {
        return;
    }
    auto& labels = mFrames[slot].TimelineLabels;
    if (labels.size() >= kTimelineMarksPerFrame) {
        return;
    }
    vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, mTimelinePool,
                        slot * kTimelineMarksPerFrame + static_cast<uint32_t>(labels.size()));
    labels.push_back(mark);
}

void Oot3dVulkanGpuProfiler::ReadTimeline(uint32_t slot) {
    const auto& labels = mFrames[slot].TimelineLabels;
    if (labels.size() < 2U) {
        return;
    }
    if (labels.size() >= kTimelineMarksPerFrame) {
        ++mTimelineOverflowFrames;
    }
    std::vector<uint64_t> ticks(labels.size());
    if (vkGetQueryPoolResults(mDevice, mTimelinePool, slot * kTimelineMarksPerFrame,
                              static_cast<uint32_t>(ticks.size()),
                              ticks.size() * sizeof(uint64_t), ticks.data(), sizeof(uint64_t),
                              VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) {
        return;
    }
    const double milliseconds = mNanosecondsPerTick / 1'000'000.0;
    for (size_t index = 0; index + 1U < ticks.size(); ++index) {
        if (ticks[index + 1U] < ticks[index]) {
            continue;
        }
        auto& total = mTimelineTotals[labels[index + 1U].OwnsPrevious
                                          ? labels[index + 1U].Label : labels[index].Label];
        total.Milliseconds += static_cast<double>(ticks[index + 1U] - ticks[index]) * milliseconds;
        ++total.Segments;
    }
    if (++mTimelineFrames == 300U) {
        ReportTimeline();
    }
}

void Oot3dVulkanGpuProfiler::ReportTimeline() {
    if (mTimelineFrames == 0U) {
        return;
    }
    std::vector<std::pair<double, const std::string*>> rows;
    double sum = 0.0;
    for (const auto& [label, total] : mTimelineTotals) {
        rows.emplace_back(total.Milliseconds / mTimelineFrames, &label);
        sum += total.Milliseconds / mTimelineFrames;
    }
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::fprintf(stderr, "[gpu-timeline] frames=%u total_ms=%.3f overflow_frames=%u\n",
                 mTimelineFrames, sum, mTimelineOverflowFrames);
    for (const auto& [ms, label] : rows) {
        const auto& total = mTimelineTotals[*label];
        std::fprintf(stderr, "[gpu-timeline] %8.3f ms  x%.1f  %s\n", ms,
                     static_cast<double>(total.Segments) / mTimelineFrames, label->c_str());
    }
    mTimelineTotals.clear();
    mTimelineFrames = 0U;
    mTimelineOverflowFrames = 0U;
}

void Oot3dVulkanGpuProfiler::TraceFrameGap(const uint64_t* ticks) {
    if (ticks[1] < ticks[0]) return;
    const double milliseconds = mNanosecondsPerTick / 1'000'000.0;
    if (mGapTraceLastEnd != 0U && ticks[0] >= mGapTraceLastEnd) {
        const double busy = static_cast<double>(ticks[1] - ticks[0]) * milliseconds;
        mGapTraceBusy += busy;
        mGapTraceIdle += static_cast<double>(ticks[0] - mGapTraceLastEnd) * milliseconds;
        mGapTraceMaxBusy = std::max(mGapTraceMaxBusy, busy);
        mGapTraceOver60Hz += busy > 1000.0 / 60.0 ? 1U : 0U;
        if (++mGapTraceFrames == 60U) {
            std::fprintf(stderr, "[gpu-gap] frames=60 busy_ms=%.3f idle_ms=%.3f max_busy_ms=%.3f over_16_7=%u\n",
                         mGapTraceBusy / 60.0, mGapTraceIdle / 60.0, mGapTraceMaxBusy, mGapTraceOver60Hz);
            mGapTraceMaxBusy = 0.0;
            mGapTraceOver60Hz = 0U;
            mGapTraceBusy = mGapTraceIdle = 0.0;
            mGapTraceFrames = 0U;
        }
    }
    mGapTraceLastEnd = ticks[1];
}

void Oot3dVulkanGpuProfiler::Shutdown() {
    if (mDevice != VK_NULL_HANDLE && mPool != VK_NULL_HANDLE) {
        vkDestroyQueryPool(mDevice, mPool, nullptr);
    }
    if (mDevice != VK_NULL_HANDLE && mTimelinePool != VK_NULL_HANDLE) {
        vkDestroyQueryPool(mDevice, mTimelinePool, nullptr);
    }
    mTimelinePool = VK_NULL_HANDLE;
    mTimelineTotals.clear();
    mTimelineFrames = 0U;
    mDevice = VK_NULL_HANDLE;
    mPool = VK_NULL_HANDLE;
    mNanosecondsPerTick = 0.0;
    mFrames = {};
    mTimingFrame = false;
    mCoverage = {};
    mGapTraceLastEnd = mGapTraceFrames = mGapTraceOver60Hz = 0;
    mGapTraceBusy = mGapTraceIdle = mGapTraceMaxBusy = 0;
    for (auto& samples : mPassSamples) samples.clear();
}

uint32_t Oot3dVulkanGpuProfiler::Query(
    uint32_t slot, Extension::GpuProfileScope scope, bool end) const {
    return slot * Extension::kGpuProfileQueriesPerFrame + mFrames[slot].Plan.Query(scope, end);
}

void Oot3dVulkanGpuProfiler::RecordReadbackWait(uint32_t slot, double milliseconds) {
    if (mPool && mTimingFrame && slot < kFramesInFlight) {
        ++mFrames[slot].Readbacks;
        mFrames[slot].ReadbackWaitMs += milliseconds;
    }
}

void Oot3dVulkanGpuProfiler::RecordPassWindow(uint64_t frameIndex) {
    const auto frameCount = mPassSamples.front().size();
    if (frameCount < 240U) return;
    const double divisor = std::max(1U, mCoverage.Frames);
    std::fprintf(stderr,
        "TRIAEVUM_GPU_COVERAGE frame=%llu complete=%u dropped_intervals=%u "
        "mean_covered_ms=%.3f mean_uncovered_ms=%.3f mean_overlap_ms=%.3f "
        "readbacks=%u mean_cpu_readback_wait_ms=%.3f\n",
        static_cast<unsigned long long>(frameIndex), mCoverage.Frames, mCoverage.Dropped,
        mCoverage.Covered / divisor, mCoverage.Uncovered / divisor, mCoverage.Overlap / divisor,
        mCoverage.Readbacks, mCoverage.ReadbackWaitMs / frameCount);
    for (size_t index = 0; index < mPassSamples.size(); ++index) {
        auto& samples = mPassSamples[index];
        if (samples.empty()) continue;
        std::sort(samples.begin(), samples.end());
        const auto percentile = [&](size_t percent) {
            return samples[(samples.size() * percent + 99U) / 100U - 1U];
        };
        std::fprintf(stderr,
            "TRIAEVUM_GPU_PASS frame=%llu window=%zu pass=%s samples=%zu "
            "p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f calls=%u\n",
            static_cast<unsigned long long>(frameIndex), frameCount, kScopeBeginLabels[index],
            samples.size(), percentile(50U), percentile(95U), percentile(99U), samples.back(), mCoverage.Calls[index]);
        samples.clear();
    }
    mCoverage = {};
}

std::optional<Oot3dVulkanGpuTimings>
Oot3dVulkanGpuProfiler::BeginFrame(
    uint32_t slot, uint64_t frameIndex, VkCommandBuffer commandBuffer, bool reportPassTimings) {
    mTimingFrame = mDetailed || reportPassTimings;
    if (mPool == VK_NULL_HANDLE || slot >= kFramesInFlight ||
        commandBuffer == VK_NULL_HANDLE) {
        return std::nullopt;
    }

    auto& frame = mFrames[slot];
    if (!reportPassTimings) {
        mCoverage = {};
        for (auto& samples : mPassSamples) samples.clear();
    }
    if (!mTimingFrame) {
        frame.Pending = false;
        return std::nullopt;
    }
    std::optional<Oot3dVulkanGpuTimings> result;
    if (frame.Pending) {
        // This slot has passed its fence. Read only the contiguous written prefix,
        // with no WAIT_BIT and a single driver call regardless of pass count.
        std::array<uint64_t, Extension::kGpuProfileQueriesPerFrame> ticks;
        const auto count = frame.Plan.QueryCount();
        if (vkGetQueryPoolResults(mDevice, mPool, slot * Extension::kGpuProfileQueriesPerFrame,
                                  count, count * sizeof(uint64_t), ticks.data(), sizeof(uint64_t),
                                  VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            const auto totals = frame.Plan.Measure({ticks.data(), count}, mTimestampMask);
            const auto ms = mNanosecondsPerTick / 1'000'000.0;
            if (frame.Replay && totals.Calls[0]) {
                using Scope = Extension::GpuProfileScope;
                const auto& r = *frame.Replay;
                const auto duration = [&](Scope scope) {
                    const auto i = static_cast<size_t>(scope);
                    return !frame.Plan.Dropped() && totals.Calls[i] ? totals.Ticks[i] * ms : -1.0;
                };
                std::fprintf(
                    stderr,
                    "TRIAEVUM_FRAME_GEN frame=%llu kind=%s source=%llu alpha=%.4f repeated=%d "
                    "native_replays=%llu native_draws=%llu visual_draws=%llu "
                    "match_ms=%.4f analysis_ms=%.4f sample_ms=%.4f gpu_ms=%.4f "
                    "native_ms=%.4f visual_ms=%.4f pica_ms=%.4f transfer_ms=%.4f "
                    "capture_ms=%.4f derive_ms=%.4f scanout_ms=%.4f overlay_ms=%.4f "
                    "native_captures=%llu native_derived=%llu native_capture_hits=%llu native_derive_hits=%llu "
                    "visual_captures=%llu visual_derived=%llu visual_capture_hits=%llu visual_derive_hits=%llu "
                    "dropped=%u\n",
                    static_cast<unsigned long long>(frame.FrameIndex), r.Kind,
                    static_cast<unsigned long long>(r.Source), r.Alpha, r.Repeated,
                    static_cast<unsigned long long>(r.NativeReplays), static_cast<unsigned long long>(r.NativeDraws),
                    static_cast<unsigned long long>(r.VisualDraws), r.MatchingNs / 1e6, r.AnalysisNs / 1e6,
                    r.SamplingNs / 1e6, totals.Ticks[0] * ms, duration(Scope::NativeReplay),
                    duration(Scope::VisualReplay), duration(Scope::NativePica), duration(Scope::DisplayTransfer),
                    duration(Scope::TextureCapture), duration(Scope::TextureDerive), duration(Scope::Scanout),
                    duration(Scope::Overlay), static_cast<unsigned long long>(r.NativeCopies.Captures),
                    static_cast<unsigned long long>(r.NativeCopies.Derived),
                    static_cast<unsigned long long>(r.NativeCopies.CaptureHits),
                    static_cast<unsigned long long>(r.NativeCopies.DeriveHits),
                    static_cast<unsigned long long>(r.VisualCopies.Captures),
                    static_cast<unsigned long long>(r.VisualCopies.Derived),
                    static_cast<unsigned long long>(r.VisualCopies.CaptureHits),
                    static_cast<unsigned long long>(r.VisualCopies.DeriveHits), frame.Plan.Dropped());
            }
            const bool report = reportPassTimings && frame.ReportPassTimings;
            Oot3dVulkanGpuTimings timings{};
            for (size_t i = 0; i < totals.Calls.size(); ++i) {
                if (!totals.Calls[i] || (i && frame.Plan.Dropped())) continue;
                const double elapsed = totals.Ticks[i] * ms;
                StoreTiming(timings, static_cast<Extension::GpuProfileScope>(i), elapsed);
                if (report) {
                    mPassSamples[i].push_back(elapsed);
                    mCoverage.Calls[i] += totals.Calls[i];
                }
            }
            result = timings;
            if (report) {
                mCoverage.Dropped += frame.Plan.Dropped();
                mCoverage.Readbacks += frame.Readbacks;
                mCoverage.ReadbackWaitMs += frame.ReadbackWaitMs;
                if (frame.SamplePasses && !frame.Plan.Dropped()) {
                    ++mCoverage.Frames;
                    mCoverage.Covered += totals.Covered * ms;
                    mCoverage.Uncovered += (totals.Ticks[0] - totals.Covered) * ms;
                    mCoverage.Overlap += totals.Overlap * ms;
                }
                RecordPassWindow(frame.FrameIndex);
            }
            if (mGapTrace) TraceFrameGap(ticks.data());
        }
        if (mTimelinePool != VK_NULL_HANDLE) ReadTimeline(slot);
    }

    frame.Replay.reset();
    frame.Plan.Reset();
    frame.TimelineLabels.clear();
    frame.Pending = false;
    frame.Readbacks = 0;
    frame.ReadbackWaitMs = 0;
    // Keep frame percentiles at full cadence. Sample expensive pass timestamps
    // at a stride coprime to the usual 2/3/4-frame patterns in HUD mode.
    frame.SamplePasses = mDetailed || frameIndex % 7U == 0;
    frame.FrameIndex = frameIndex;
    frame.ReportPassTimings = reportPassTimings;
    vkCmdResetQueryPool(
        commandBuffer, mPool,
        slot * Extension::kGpuProfileQueriesPerFrame,
        frame.SamplePasses ? Extension::kGpuProfileQueriesPerFrame : 2U);
    if (mTimelinePool != VK_NULL_HANDLE) {
        vkCmdResetQueryPool(commandBuffer, mTimelinePool, slot * kTimelineMarksPerFrame,
                            kTimelineMarksPerFrame);
    }
    BeginScope(
        slot, Extension::GpuProfileScope::Frame, commandBuffer);
    return result;
}

void Oot3dVulkanGpuProfiler::EndFrame(
    uint32_t slot, VkCommandBuffer commandBuffer) {
    if (!mTimingFrame || mPool == VK_NULL_HANDLE || slot >= kFramesInFlight ||
        commandBuffer == VK_NULL_HANDLE) {
        return;
    }
    auto& frame = mFrames[slot];
    for (size_t index = 1;
         index < Extension::kGpuProfileScopeCount; ++index) {
        const auto scope =
            static_cast<Extension::GpuProfileScope>(index);
        if (frame.Plan.Open(scope)) {
            EndScope(slot, scope, commandBuffer);
        }
    }
    EndScope(slot, Extension::GpuProfileScope::Frame, commandBuffer);
    frame.Pending =
        frame.Plan.Written(Extension::GpuProfileScope::Frame);
}

void Oot3dVulkanGpuProfiler::BeginScope(
    uint32_t slot, Extension::GpuProfileScope scope,
    VkCommandBuffer commandBuffer) {
    if (static_cast<size_t>(scope) < Extension::kGpuProfileScopeCount) {
        Mark(slot, kScopeBeginLabels[static_cast<size_t>(scope)], commandBuffer);
    }
    if (mPool == VK_NULL_HANDLE || slot >= kFramesInFlight ||
        commandBuffer == VK_NULL_HANDLE ||
        !mTimingFrame ||
        (!mFrames[slot].SamplePasses && scope != Extension::GpuProfileScope::Frame) ||
        !mFrames[slot].Plan.Begin(scope)) {
        return;
    }
    vkCmdWriteTimestamp(
        commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        mPool, Query(slot, scope, false));
}

void Oot3dVulkanGpuProfiler::EndScope(
    uint32_t slot, Extension::GpuProfileScope scope,
    VkCommandBuffer commandBuffer) {
    if (static_cast<size_t>(scope) < Extension::kGpuProfileScopeCount &&
        (!mTimingFrame || (slot < kFramesInFlight && mFrames[slot].Plan.Open(scope)))) {
        Mark(slot, kScopeEndLabels[static_cast<size_t>(scope)], commandBuffer);
    }
    if (mPool == VK_NULL_HANDLE || slot >= kFramesInFlight ||
        commandBuffer == VK_NULL_HANDLE ||
        !mTimingFrame ||
        !mFrames[slot].Plan.End(scope)) {
        return;
    }
    vkCmdWriteTimestamp(
        commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
        mPool, Query(slot, scope, true));
}

} // namespace Fast

#endif
