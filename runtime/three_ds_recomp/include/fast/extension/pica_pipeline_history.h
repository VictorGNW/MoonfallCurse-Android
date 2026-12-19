#pragma once

#include "fast/extension/pica_pipeline_manifest.h"
#include "fast/renderer/cache_file.h"
#include <algorithm>
#include <bit>
#include <optional>

namespace Fast::Extension {

// Render-thread only. Keep the costliest unique recipes observed this session.
// Use earlier sessions to fill spare slots. No driver data, bytecode or paths
// supplied by a recipe are accepted. Load and publish outside the draw loop.
class PicaPipelineHistory {
  public:
    using Entry = PicaGraphicsPipelineManifestEntry;
    static constexpr size_t Capacity = 24;
    static constexpr double ThresholdMs = 16.0;
    static constexpr uintmax_t MaxBytes = 256 * 1024;

    void Open(std::filesystem::path path) {
        *this = {};
        mPath = std::move(path);
        std::error_code ec;
        if (!Enabled() || std::filesystem::file_size(mPath, ec) > MaxBytes || ec) return;
        try {
            PicaGraphicsPipelineManifest manifest;
            if (manifest.Load(mPath, nullptr, true) && manifest.Entries().size() <= Capacity)
                for (const auto& entry : manifest.Entries())
                    if (entry.NriFragmentAvailable && !entry.OutlineOcclusionOnly)
                        mPrior.push_back(entry);
        } catch (const std::exception&) {
            mPrior.clear();
        }
    }

    bool Enabled() const { return !mPath.empty(); }
    std::span<const Entry> Prior() const { return mPrior; }
    size_t Observed() const { return mSlow.size(); }

    bool Observe(Entry entry, double pipelineMs) {
        if (!Enabled() || !(pipelineMs >= ThresholdMs) || !entry.NriFragmentAvailable ||
            entry.OutlineOcclusionOnly || !entry.Valid() ||
            (!mSlow.empty() && entry.DescriptorSchemaVersion != mSlow.front().Recipe.DescriptorSchemaVersion))
            return false;
        for (auto& sample : mSlow) {
            if (sample.Recipe.StructurallyEquivalent(entry)) {
                sample.Ms = std::max(sample.Ms, pipelineMs);
                ++sample.Recipe.ObservationCount;
                return true;
            }
        }
        entry.ObservationCount = 1;
        if (mSlow.size() < Capacity) {
            mSlow.push_back({pipelineMs, std::move(entry)});
        } else {
            auto least = std::min_element(mSlow.begin(), mSlow.end(),
                [](const auto& a, const auto& b) { return a.Ms < b.Ms; });
            if (pipelineMs <= least->Ms) return false;
            *least = {pipelineMs, std::move(entry)};
        }
        return true;
    }

    bool Save() const {
        if (mSlow.empty()) return true;
        try {
            std::vector<Entry> entries;
            // Start the next session with the most expensive stalls. Sort
            // pointers on the checkpoint worker, not recipes on the draw path.
            std::vector<const Sample*> ranked;
            for (const auto& sample : mSlow) ranked.push_back(&sample);
            std::stable_sort(ranked.begin(), ranked.end(),
                [](auto a, auto b) { return a->Ms > b->Ms; });
            for (auto sample : ranked) entries.push_back(sample->Recipe);
            const auto schema = entries.front().DescriptorSchemaVersion;
            for (const auto& old : mPrior) {
                if (entries.size() == Capacity) break;
                if (old.DescriptorSchemaVersion == schema &&
                    std::none_of(entries.begin(), entries.end(),
                        [&](const auto& e) { return e.StructurallyEquivalent(old); }))
                    entries.push_back(old);
            }
            Renderer::StagedCacheFile stage(mPath);
            if (!WritePicaGraphicsPipelineManifest(stage.Temporary(), schema, entries, nullptr, true) ||
                std::filesystem::file_size(stage.Temporary()) > MaxBytes) return false;
            PicaGraphicsPipelineManifest verify;
            if (!verify.Load(stage.Temporary(), nullptr, true) || verify.Entries().size() != entries.size()) return false;
            for (size_t i = 0; i < entries.size(); ++i)
                if (!verify.Entries()[i].StructurallyEquivalent(entries[i])) return false;
            stage.Publish();
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }

  private:
    struct Sample { double Ms; Entry Recipe; };
    std::filesystem::path mPath;
    std::vector<Entry> mPrior;
    std::vector<Sample> mSlow;
};

// A loading screen can have different attachments and vertex artifacts from
// the scene that recorded a recipe. Retry transient mismatches in later rounds.
// Bit order preserves cost priority without allocating on the render thread.
class PicaReplaySchedule {
  public:
    static_assert(PicaPipelineHistory::Capacity < 32);
    void Reset(size_t count) {
        *this = {};
        mPending = (1U << std::min(count, PicaPipelineHistory::Capacity)) - 1U;
    }

    bool Due(uint64_t frame) const {
        return mPending || (mDeferred && frame >= mResume);
    }

    std::optional<size_t> Take(uint64_t frame, uint32_t eligible = UINT32_MAX) {
        if (!Due(frame))
            return {};
        if (!mPending) {
            mPending = mDeferred;
            mDeferred = 0;
            ++mRound;
        }
        // Resident recipes can advance while a worker scans the disk cache.
        // Keep the other bits intact, without consuming a retry.
        const auto ready = mPending & eligible;
        if (!ready)
            return {};
        const size_t index = std::countr_zero(ready);
        mPending &= ~(1U << index);
        return index;
    }

    // Skip transient profile mismatches without spending the frame's one
    // actual preparation request. Each bit is visited at most once per round.
    template <class Compatible>
    std::optional<size_t> TakeMatching(uint64_t frame, uint32_t eligible, Compatible compatible) {
        while (auto candidate = Take(frame, eligible)) {
            if (compatible(*candidate))
                return candidate;
            Defer(*candidate, frame);
        }
        return {};
    }

    void Defer(size_t index, uint64_t frame) {
        if (mRound >= 3) {
            ++Expired;
            return;
        }
        ++Deferred;
        mDeferred |= 1U << index;
        mResume = frame + (30ULL << (2 * mRound));
    }

    size_t Deferred = 0, Expired = 0;

  private:
    uint32_t mPending = 0, mDeferred = 0, mRound = 0;
    uint64_t mResume = 0;
};

// Non-overlapping intervals on the render thread. Count a threshold once
// per frame even when several shorter completions push the sum past it.
struct PicaPipelineWaitStats {
    uint64_t Frame = 0, WorstFrame = 0, FramesOver100 = 0, FramesOver1000 = 0;
    double FrameMs = 0, MaxFrameMs = 0;
    double ShaderWaitMs = 0, PipelineWaitMs = 0, MaxShaderWaitMs = 0, MaxPipelineWaitMs = 0;
    uint64_t SlowDraws = 0, Hitches = 0, Freezes = 0;
    double MaximumCompleteMilliseconds = 0;

    void Record(uint64_t frame, double shaderMs, double pipelineMs) {
        if (Frame != frame) {
            Frame = frame;
            FrameMs = 0;
        }
        ShaderWaitMs += shaderMs;
        PipelineWaitMs += pipelineMs;
        MaxShaderWaitMs = std::max(MaxShaderWaitMs, shaderMs);
        MaxPipelineWaitMs = std::max(MaxPipelineWaitMs, pipelineMs);
        const double ms = shaderMs + pipelineMs;
        MaximumCompleteMilliseconds = std::max(MaximumCompleteMilliseconds, ms);
        SlowDraws += ms >= PicaPipelineHistory::ThresholdMs;
        Hitches += ms >= 100;
        Freezes += ms >= 1000;
        const double previous = FrameMs;
        FrameMs += ms;
        FramesOver100 += previous < 100 && FrameMs >= 100;
        FramesOver1000 += previous < 1000 && FrameMs >= 1000;
        if (FrameMs > MaxFrameMs) {
            MaxFrameMs = FrameMs;
            WorstFrame = frame;
        }
    }
};

} // namespace Fast::Extension
