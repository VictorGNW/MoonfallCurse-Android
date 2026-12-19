#pragma once

#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace Fast::Renderer3ds {

inline bool PicaReplayProfilingEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("TRIAEVUM_FRAME_GEN_PROFILE");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

enum class PicaReplayStage { Native, Visual };

// Counts come from completed CPU recording scopes. They are kept separate
// from GPU timestamp durations, which can include unrelated passes.
struct PicaReplayCopies {
    uint64_t Captures = 0, Derived = 0, CaptureHits = 0, DeriveHits = 0;

    void AddInterval(const PicaReplayCopies& begin, const PicaReplayCopies& end) {
        Captures += end.Captures - begin.Captures;
        Derived += end.Derived - begin.Derived;
        CaptureHits += end.CaptureHits - begin.CaptureHits;
        DeriveHits += end.DeriveHits - begin.DeriveHits;
    }
};

struct PicaReplayProfile {
    const char* Kind = "none"; // Static labels only, retained until the slot fence.
    float Alpha = -1.0F;
    uint64_t Source = 0;
    uint64_t NativeDraws = 0;
    uint64_t VisualDraws = 0;
    uint64_t NativeReplays = 0;
    uint64_t MatchingNs = 0;
    uint64_t AnalysisNs = 0;
    uint64_t SamplingNs = 0;
    bool Repeated = false;
    PicaReplayCopies NativeCopies, VisualCopies;
};

} // namespace Fast::Renderer3ds
