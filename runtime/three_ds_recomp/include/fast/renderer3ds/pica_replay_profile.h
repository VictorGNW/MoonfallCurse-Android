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
};

} // namespace Fast::Renderer3ds
