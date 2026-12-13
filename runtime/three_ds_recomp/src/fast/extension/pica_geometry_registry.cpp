#include "fast/extension/pica_geometry_registry.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <utility>

namespace Fast::Extension {
namespace {

constexpr uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

template <typename Value> void HashValue(uint64_t& hash, const Value& value) {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    for (size_t index = 0; index < sizeof(Value); ++index) {
        hash = (hash ^ bytes[index]) * kFnvPrime;
    }
}

bool AlignPayload(std::vector<uint8_t>& payload, size_t alignment, uint64_t& offset) {
    if (alignment == 0U || payload.size() > std::numeric_limits<size_t>::max() - (alignment - 1U)) {
        return false;
    }
    const size_t aligned = (payload.size() + alignment - 1U) & ~(alignment - 1U);
    payload.resize(aligned);
    offset = aligned;
    return true;
}

bool AppendPayload(std::vector<uint8_t>& payload, std::span<const uint8_t> bytes, size_t alignment, uint64_t& offset) {
    if (!AlignPayload(payload, alignment, offset) ||
        bytes.size() > std::numeric_limits<size_t>::max() - payload.size()) {
        return false;
    }
    payload.insert(payload.end(), bytes.begin(), bytes.end());
    return true;
}

uint64_t StructuralSignature(const PicaGeometryRequest& request) {
    uint64_t hash = kFnvOffset;
    HashValue(hash, request.Indexed);
    HashValue(hash, request.IndicesAre16Bit);
    HashValue(hash, request.VertexCount);
    HashValue(hash, request.BuildPackedStreams);
    for (const auto& stream : request.VertexStreams) {
        HashValue(hash, stream.Binding.Binding);
        HashValue(hash, stream.Binding.ByteStride);
        HashValue(hash, stream.Binding.PerInstance);
        HashValue(hash, stream.Bytes.size());
    }
    for (const auto& attribute : request.VertexAttributes) {
        HashValue(hash, attribute.Location);
        HashValue(hash, attribute.Binding);
        HashValue(hash, attribute.Scalar);
        HashValue(hash, attribute.ComponentCount);
        HashValue(hash, attribute.ByteOffset);
    }
    HashValue(hash, request.IndexBytes.size());
    return hash == 0U ? 1U : hash;
}

// A layout describes conversion only. It does not depend on guest pointers,
// vertex contents, index values, counts or geometry lifetime. Retaining the
// immutable result also lets shadow, scene and seam consumers share it.
struct LayoutCache {
    struct Entry {
        std::vector<PicaNriSourceVertexBinding> Bindings;
        std::vector<PicaNriSourceVertexAttribute> Attributes;
        std::shared_ptr<const PicaNriVertexInputLayout> Layout;

        bool Matches(const PicaGeometryRequest& request) const {
            if (!Layout || Bindings.size() != request.VertexStreams.size() ||
                Attributes.size() != request.VertexAttributes.size()) return false;
            for (size_t i = 0; i < Bindings.size(); ++i) {
                const auto& a = Bindings[i];
                const auto& b = request.VertexStreams[i].Binding;
                if (a.Binding != b.Binding || a.ByteStride != b.ByteStride || a.PerInstance != b.PerInstance)
                    return false;
            }
            for (size_t i = 0; i < Attributes.size(); ++i) {
                const auto& a = Attributes[i];
                const auto& b = request.VertexAttributes[i];
                if (a.Location != b.Location || a.Binding != b.Binding || a.Scalar != b.Scalar ||
                    a.ComponentCount != b.ComponentCount || a.ByteOffset != b.ByteOffset) return false;
            }
            return true;
        }
    };
    std::array<Entry, 8> Entries;
    size_t Next = 0;

    std::shared_ptr<const PicaNriVertexInputLayout> Resolve(
        const PicaGeometryRequest& request, PicaGeometryRegistryStats& stats) {
        for (const auto& e : Entries) {
            if (e.Matches(request)) {
                ++stats.LayoutHits;
                return e.Layout;
            }
        }
        ++stats.LayoutMisses;
        auto& e = Entries[Next];
        Next = (Next + 1) % Entries.size();
        e.Layout.reset();
        e.Bindings.clear();
        e.Bindings.reserve(request.VertexStreams.size());
        for (const auto& stream : request.VertexStreams) e.Bindings.push_back(stream.Binding);
        e.Attributes.assign(request.VertexAttributes.begin(), request.VertexAttributes.end());
        e.Layout = std::make_shared<const PicaNriVertexInputLayout>(
            BuildPicaNriVertexInputLayout(e.Bindings, e.Attributes));
        return e.Layout;
    }
};

bool BuildPreparedGeometry(const PicaGeometryRequest& request, uint64_t structuralSignature,
                           PicaPreparedGeometry& prepared, LayoutCache& layouts, PicaGeometryRegistryStats& stats) {
    // Keep ordinary transient allocations between draws. Do not pin
    // unusually large transient payloads for the rest of the session.
    if (prepared.Payload.capacity() > (4u << 20)) prepared.Payload = std::vector<uint8_t>{};
    prepared.Payload.clear();
    prepared.SourceBindings.clear();
    prepared.PackedBindings.clear();
    prepared.PackedError.clear();
    prepared.PackedValid = false;
    prepared.Layout.reset();
    prepared.IndexOffset = 0;
    prepared.Identity = request.Identity;
    prepared.ContentVersion = request.ContentVersion;
    prepared.StructuralSignature = structuralSignature;
    prepared.LastUsedFrame = request.FrameId;
    prepared.Indexed = request.Indexed;
    prepared.VertexOrIndexCount = request.VertexCount;
    prepared.SourceBindings.reserve(request.VertexStreams.size());
    for (const auto& stream : request.VertexStreams) {
        if (stream.Binding.ByteStride == 0U || stream.Bytes.empty()) {
            return false;
        }
        uint64_t offset = 0;
        if (!AppendPayload(prepared.Payload, stream.Bytes, 16U, offset)) {
            return false;
        }
        prepared.SourceBindings.push_back(
            { stream.Binding.Binding, offset, stream.Bytes.size(), stream.Binding.ByteStride });
    }

    if (request.BuildPackedStreams) {
        const size_t originalBytes = prepared.Payload.size();
        prepared.Layout = layouts.Resolve(request, stats);
        const auto& layout = *prepared.Layout;
        prepared.PackedValid = layout.Valid() && !layout.Bindings.empty();
        if (!prepared.PackedValid) {
            prepared.PackedError = layout.Valid() ? "PICA vertex streams and attributes are required" : layout.Error;
        } else {
            // Layout builder emits binding groups in source order, with
            // attributes sorted by location. Unreferenced streams have no group.
            size_t next = 0;
            auto remaining = std::span(layout.Attributes);
            prepared.PackedBindings.reserve(layout.Bindings.size());
            for (size_t i = 0; i < request.VertexStreams.size() && next < layout.Bindings.size(); ++i) {
                const auto& src = request.VertexStreams[i];
                const auto& out = layout.Bindings[next];
                if (src.Binding.Binding != out.Binding) continue;
                ++next;
                const size_t count = out.ByteStride / (4U * sizeof(float));
                const auto group = remaining.first(count);
                remaining = remaining.subspan(count);
                const bool identical = src.Binding.ByteStride == out.ByteStride &&
                    src.Bytes.size() % out.ByteStride == 0 &&
                    std::all_of(group.begin(), group.end(), [](const auto& attr) {
                        return attr.SourceScalar == PicaNriVertexScalar::Float &&
                               attr.SourceComponentCount == 4 && attr.SourceByteOffset == attr.ByteOffset;
                    });
                if (identical) {
                    prepared.PackedBindings.push_back(prepared.SourceBindings[i]);
                    continue;
                }
                uint64_t offset = 0;
                if (!AlignPayload(prepared.Payload, 16U, offset)) return false;
                if (!AppendPackedPicaNriVertexBinding(src.Binding, group, out.ByteStride, src.Bytes,
                                                      prepared.Payload, &prepared.PackedError)) {
                    prepared.PackedValid = false;
                    prepared.Payload.resize(originalBytes);
                    prepared.PackedBindings.clear();
                    break;
                }
                prepared.PackedBindings.push_back({out.Binding, offset, prepared.Payload.size() - offset, out.ByteStride});
            }
        }
    }

    if (!request.Indexed) {
        return request.VertexCount != 0U;
    }
    const size_t indexSize = request.IndicesAre16Bit ? 2U : 1U;
    if (request.IndexBytes.empty() || request.IndexBytes.size() % indexSize != 0U) {
        return false;
    }
    if (!AlignPayload(prepared.Payload, 4U, prepared.IndexOffset)) {
        return false;
    }
    if (request.IndicesAre16Bit) {
        if (request.IndexBytes.size() > std::numeric_limits<size_t>::max() - prepared.Payload.size()) {
            return false;
        }
        prepared.Payload.insert(prepared.Payload.end(), request.IndexBytes.begin(), request.IndexBytes.end());
    } else {
        if (request.IndexBytes.size() >
            (std::numeric_limits<size_t>::max() - prepared.Payload.size()) / sizeof(uint16_t)) {
            return false;
        }
        const size_t byteOffset = prepared.Payload.size();
        prepared.Payload.resize(byteOffset + request.IndexBytes.size() * sizeof(uint16_t));
        for (size_t index = 0; index < request.IndexBytes.size(); ++index) {
            const uint16_t expanded = request.IndexBytes[index];
            std::memcpy(prepared.Payload.data() + byteOffset + index * sizeof(uint16_t), &expanded, sizeof(expanded));
        }
    }
    const size_t indexCount = request.IndexBytes.size() / indexSize;
    if (indexCount > std::numeric_limits<uint32_t>::max()) {
        return false;
    }
    prepared.VertexOrIndexCount = static_cast<uint32_t>(indexCount);
    return prepared.VertexOrIndexCount != 0U;
}

} // namespace

struct PicaGeometryRegistry::Impl {
    explicit Impl(size_t capacity) : Capacity(std::max<size_t>(capacity, 1U)) {
    }

    size_t Capacity = 1U;
    std::unordered_map<uint64_t, PicaPreparedGeometry> Entries;
    PicaPreparedGeometry Transient;
    LayoutCache Layouts;
    std::vector<uint64_t> EvictedIdentities;
    PicaGeometryRegistryStats Statistics;
};

PicaGeometryRegistry::PicaGeometryRegistry(size_t capacity) : mImpl(std::make_unique<Impl>(capacity)) {
}

PicaGeometryRegistry::~PicaGeometryRegistry() = default;

PicaGeometryResolveResult PicaGeometryRegistry::Resolve(const PicaGeometryRequest& request) {
    const uint64_t structuralSignature = StructuralSignature(request);
    const bool cacheable = request.IdentityAvailable && request.Identity != 0U && request.ContentVersion != 0U;
    if (!cacheable) {
        ++mImpl->Statistics.DynamicBuilds;
        if (!BuildPreparedGeometry(request, structuralSignature, mImpl->Transient, mImpl->Layouts, mImpl->Statistics)) {
            return {};
        }
        if (request.BuildPackedStreams && !mImpl->Transient.PackedValid) {
            ++mImpl->Statistics.PackedBuildFailures;
        }
        return { &mImpl->Transient, false, false };
    }

    auto found = mImpl->Entries.find(request.Identity);
    if (found != mImpl->Entries.end() && found->second.ContentVersion == request.ContentVersion &&
        found->second.StructuralSignature == structuralSignature) {
        found->second.LastUsedFrame = request.FrameId;
        ++mImpl->Statistics.Hits;
        mImpl->Statistics.Entries = mImpl->Entries.size();
        return { &found->second, true, true };
    }

    PicaPreparedGeometry prepared;
    if (!BuildPreparedGeometry(request, structuralSignature, prepared, mImpl->Layouts, mImpl->Statistics)) {
        return {};
    }
    if (request.BuildPackedStreams && !prepared.PackedValid) {
        ++mImpl->Statistics.PackedBuildFailures;
    }
    ++mImpl->Statistics.Misses;
    if (found != mImpl->Entries.end()) {
        ++mImpl->Statistics.Updates;
        found->second = std::move(prepared);
    } else {
        if (mImpl->Entries.size() >= mImpl->Capacity) {
            const auto oldest =
                std::min_element(mImpl->Entries.begin(), mImpl->Entries.end(), [](const auto& left, const auto& right) {
                    return left.second.LastUsedFrame < right.second.LastUsedFrame;
                });
            if (oldest != mImpl->Entries.end()) {
                mImpl->EvictedIdentities.push_back(oldest->first);
                mImpl->Entries.erase(oldest);
                ++mImpl->Statistics.Evictions;
            }
        }
        found = mImpl->Entries.emplace(request.Identity, std::move(prepared)).first;
    }
    mImpl->Statistics.Entries = mImpl->Entries.size();
    return { &found->second, false, true };
}

std::vector<uint64_t> PicaGeometryRegistry::TakeEvictedIdentities() {
    auto evicted = std::move(mImpl->EvictedIdentities);
    mImpl->EvictedIdentities.clear();
    return evicted;
}

PicaGeometryRegistryStats PicaGeometryRegistry::Stats() const {
    auto stats = mImpl->Statistics;
    stats.Entries = mImpl->Entries.size();
    return stats;
}

void PicaGeometryRegistry::Clear() {
    mImpl->Entries.clear();
    mImpl->Transient = {};
    mImpl->Layouts = {};
    mImpl->EvictedIdentities.clear();
    mImpl->Statistics = {};
}

} // namespace Fast::Extension
