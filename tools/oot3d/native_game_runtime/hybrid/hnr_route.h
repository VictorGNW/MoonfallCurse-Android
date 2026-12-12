#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Oot3dNativeGame::Hnr {

// CPU contract for a *single* experimental family: untextured float3
// triangles, solid RGBA, full viewport, depth test/write, no other effects.
// No PICA register dependencies, no borrowed payloads, no production allowlist.
struct SequenceKey {
    uint64_t Generation, Refresh, Namespace, Sequence;
    bool operator==(const SequenceKey&) const = default;
};

enum class Operation { Draw, Fill, Transfer, Readback, Present };
struct EventKey {
    SequenceKey Scope;
    uint64_t Ordinal, Submission;
    Operation Kind;
    bool operator==(const EventKey&) const = default;
};

struct Resource {
    uint32_t Address, Bytes;
    uint64_t Version;
    bool operator==(const Resource&) const = default;
    uint64_t End() const { return uint64_t{Address} + Bytes; }
    bool Valid() const { return Address && Version && Bytes && End() <= (uint64_t{1} << 32); }
    bool Overlaps(Resource other) const {
        return Address < other.End() && other.Address < End();
    }
};

// One short-lived binding set per candidate. Do not infer independent
// allocations from different handles: check physical byte ranges. No eviction
// policy or second source of truth for the renderer's persistent caches.
struct Bindings {
    Resource Positions, Color, Depth;
    bool operator==(const Bindings&) const = default;

    bool Valid() const {
        return Positions.Valid() && Color.Valid() && Depth.Valid() &&
               !Positions.Overlaps(Color) && !Positions.Overlaps(Depth) && !Color.Overlaps(Depth);
    }

    void Invalidate(uint32_t address, uint32_t bytes) {
        const Resource write{address, bytes, 1};
        for (auto* slot : {&Positions, &Color, &Depth})
            if (!write.Valid() || slot->Overlaps(write))
                slot->Version = 0;
    }
};

struct MaterialKey {
    uint64_t Revision, Material;
    uint32_t SourcePc;
    bool operator==(const MaterialKey&) const = default;
};

struct NativeDrawPacket {
    EventKey Event;
    MaterialKey Key;
    Bindings Resources;
    uint32_t VertexCount;
    uint16_t Width, Height;
    std::array<float, 16> ModelViewProjection;
    std::array<uint8_t, 4> Rgba;
};

struct Proof {
    MaterialKey Allowed{};
    bool StaticOpaque = false;
    bool FormatsAndStateMatch = false;
    bool SideEffectsPreserved = false;
};

enum class Readiness { Unsupported, Ready, Error };
enum class Result { Original, Native, Failed };

inline bool FitsFloat3Triangles(uint32_t count, uint64_t bytes) noexcept {
    return count && count % 3 == 0 && uint64_t{count} * 12 <= bytes;
}

inline bool Eligible(const NativeDrawPacket& packet, const Bindings& live, const Proof& proof) {
    if (!proof.StaticOpaque || !proof.FormatsAndStateMatch || !proof.SideEffectsPreserved ||
        !packet.Key.Revision || !packet.Key.Material || !packet.Key.SourcePc ||
        packet.Key != proof.Allowed || !live.Valid() || live != packet.Resources ||
        !packet.Width || !packet.Height || packet.Rgba[3] != 255 ||
        !FitsFloat3Triangles(packet.VertexCount, live.Positions.Bytes) ||
        ((live.Positions.Address | live.Color.Address | live.Depth.Address) & 3U))
        return false;
    // The prototype uses four bytes per pixel for both color and depth.
    const auto bytes = uint64_t{packet.Width} * packet.Height * 4;
    if (bytes > live.Color.Bytes || bytes > live.Depth.Bytes)
        return false;
    for (float component : packet.ModelViewProjection)
        if (!std::isfinite(component))
            return false;
    return true;
}

// Consumes the scheduler's immutable order once. Preparation must not write
// externally visible state. Backend errors are terminal, including an error
// after a partially recorded draw. Only Unsupported permits fallback.
class SequenceRouter {
public:
    explicit SequenceRouter(std::span<const EventKey> schedule) : mSchedule(schedule) {}
    SequenceRouter(const SequenceRouter&) = delete;
    SequenceRouter& operator=(const SequenceRouter&) = delete;

    template<class Prepare, class Commit, class Original>
    Result Execute(EventKey event, const NativeDrawPacket* candidate, Bindings& live,
                   const Proof& proof, Prepare prepare, Commit commit, Original original) {
        if (mStopped || mNext >= mSchedule.size() || event != mSchedule[mNext] ||
            event.Ordinal != mNext || event.Scope != mSchedule.front().Scope ||
            !event.Scope.Generation || !event.Scope.Sequence) {
            mStopped = true;
            return Result::Failed;
        }
        mStopped = true; // fail closed on exceptions or early return
        ++mNext;
        // A preparation callback can invalidate or refresh the caller's
        // storage. Commit the same immutable values that passed preflight.
        NativeDrawPacket snapshot{};
        bool native = false;
        if (event.Kind == Operation::Draw && candidate && candidate->Event == event &&
            Eligible(*candidate, live, proof)) {
            snapshot = *candidate;
            const auto ready = prepare(static_cast<const NativeDrawPacket&>(snapshot));
            if (ready == Readiness::Error)
                return Result::Failed;
            native = ready == Readiness::Ready && Eligible(snapshot, live, proof);
        }
        const bool ok = native ? commit(static_cast<const NativeDrawPacket&>(snapshot)) : original();
        // Reacquire output versions from the owner before subsequent reads.
        // An opaque original callback may have changed any binding.
        if (native) {
            live.Color.Version = 0;
            live.Depth.Version = 0;
        } else {
            live = {};
        }
        if (!ok)
            return Result::Failed;
        mStopped = false;
        return native ? Result::Native : Result::Original;
    }

    bool Complete() const { return !mStopped && mNext == mSchedule.size(); }

private:
    std::span<const EventKey> mSchedule;
    size_t mNext = 0;
    bool mStopped = false;
};
} // namespace Oot3dNativeGame::Hnr
