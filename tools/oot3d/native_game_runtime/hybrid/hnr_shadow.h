#pragma once

#include "oot3d_native_pica_vulkan_bridge.h"
#include "hnr_route.h"

#include <cinttypes>
#include <cstdio>
#include <span>

namespace Oot3dNativeGame::Hnr {

// Borrow the published schedule only for the synchronous Execute call. No
// draw views, guest addresses or texture payloads survive this scope.
struct ShadowSequence {
    using Reference = Fast::Renderer3ds::PicaCompositionDrawReference;
    using View = Fast::Renderer3ds::PicaDrawView;

    uint64_t Sequence;
    uint64_t Namespace;
    unsigned Kind;
    std::span<const Reference> Published;
    uint64_t HostFrame = 0, Resets = 0;
    size_t Identified = 0;
    size_t Draws = 0, Mismatches = 0, Opaque = 0, Candidates = 0;
    size_t Fills = 0, Transfers = 0, Materializations = 0, Presents = 0;
    uint64_t Order = 14695981039346656037ULL;
    uint64_t FirstPipeline = 0;
    uint32_t FirstPc = 0;
    bool Complete = false;
    size_t SimpleGeometry = 0;
    uint64_t SimplePipeline = 0;
    uint32_t SimplePc = 0;

    enum class Event : uint64_t { Draw, Fill, Transfer, Materialize, Present };

    void Mix(uint64_t value) noexcept {
        Order = (Order ^ value) * 1099511628211ULL;
    }

    void Record(Event event, uint64_t id) noexcept {
        Mix(static_cast<uint64_t>(event));
        Mix(id);
        switch (event) {
        case Event::Fill: ++Fills; break;
        case Event::Materialize: ++Materializations; ++Transfers; break;
        case Event::Transfer: ++Transfers; break;
        case Event::Present: ++Presents; break;
        case Event::Draw: break;
        }
    }

    // A shortlist for capture, never permission to replace a draw. In
    // particular, opaque provenance cannot establish absence of skinning.
    static bool Candidate(const View& draw) noexcept {
        using namespace Fast::Renderer3ds;
        const auto& owner = draw.Composition;
        if (owner.Layer != PicaCompositionLayer::OpaqueWorld ||
            owner.Provenance == PicaCompositionProvenance::Unknown ||
            !owner.SourcePc || owner.NativeActorGeometry || owner.NativeProjectedShadow ||
            draw.Topology != PicaTopology::TriangleList || draw.VertexCount < 3 ||
            !draw.CanonicalPipelineId || !draw.GeometryIdentityAvailable ||
            draw.AlphaTestEnabled || draw.Stencil.Enabled || !draw.DepthTestEnabled ||
            !draw.DepthWriteEnabled || draw.ColorWriteMask != 15 ||
            draw.FragmentOperationMode != 0 || !PicaBlendReplacesDestination(draw.Blend) ||
            (!draw.Blend.Enabled && draw.LogicOperation != PicaLogicOperation::Copy) ||
            !draw.FramebufferWidth || !draw.FramebufferHeight ||
            !draw.FramebufferColorPhysicalAddress || !draw.FramebufferDepthPhysicalAddress)
            return false;
        for (const auto& texture : draw.Textures)
            if (!texture.CopyReferences.empty() || !texture.NativeContentHashAvailable ||
                texture.PhysicalAddress == draw.FramebufferColorPhysicalAddress ||
                texture.PhysicalAddress == draw.FramebufferDepthPhysicalAddress)
                return false;
        return true;
    }

    // Match only the geometry shape of the CPU fixture. Never infer
    // transforms, shader semantics or material approval from the layout.
    static bool HasSimpleGeometry(const View& draw) noexcept {
        if (draw.Indexed || !draw.Textures.empty() || draw.VertexAttributes.size() != 1 ||
            draw.VertexBindings.size() != 1 || draw.BaseVertex != 0)
            return false;
        const auto& binding = draw.VertexBindings.front();
        const auto& attribute = draw.VertexAttributes.front();
        return !binding.PerInstance && binding.ByteStride == 12 &&
               attribute.Binding == binding.Binding && attribute.ByteOffset == 0 &&
               attribute.Format == Fast::Renderer3ds::PicaVertexFormat::Float &&
               attribute.ComponentCount == 3 && FitsFloat3Triangles(draw.VertexCount, binding.Bytes.size());
    }

    void Observe(const View& draw) noexcept {
        Record(Event::Draw, draw.SubmissionId);
        Mix(draw.CommandListAddress);
        Mix(draw.CommandListOffsetWords);
        Mix(draw.CanonicalPipelineId);
        const auto& identity = draw.Composition.TemporalIdentity;
        if (identity.Available()) {
            ++Identified;
            Mix(identity.Instance);
            Mix(identity.Part);
            Mix(identity.Slot);
            Mix(identity.Lifetime);
        }
        const auto actual = Fast::Renderer3ds::BuildPicaCompositionDrawReference(draw);
        const auto index = Draws++;
        if (index >= Published.size() || actual.Target.RenderTargetNamespace != Namespace ||
            actual.SubmissionId != Published[index].SubmissionId ||
            actual.Target != Published[index].Target || actual.Domain != Published[index].Domain ||
            actual.Composition != Published[index].Composition) {
            ++Mismatches;
            return;
        }
        if (draw.Composition.Layer == Fast::Renderer3ds::PicaCompositionLayer::OpaqueWorld)
            ++Opaque;
        if (!Candidate(draw)) return;
        if (++Candidates == 1) {
            FirstPipeline = draw.CanonicalPipelineId;
            FirstPc = draw.Composition.SourcePc;
        }
        if (HasSimpleGeometry(draw) && ++SimpleGeometry == 1) {
            SimplePipeline = draw.CanonicalPipelineId;
            SimplePc = draw.Composition.SourcePc;
        }
    }

    bool Matches() const noexcept {
        return Complete && Draws == Published.size() && !Mismatches;
    }

    ~ShadowSequence() {
        // Sample successes. Always surface a failed or incomplete submission.
        if (Matches() && Sequence > 3 && Sequence % 127 != 0)
            return;
        std::fprintf(stderr,
            "TRIAEVUM_HNR_SHADOW seq=%" PRIu64 " ns=%" PRIu64 " kind=%u complete=%d"
            " host=%" PRIu64 " resets=%" PRIu64 " identified=%zu"
            " expected=%zu draws=%zu mismatches=%zu opaque=%zu candidates=%zu"
            " first_pc=%08" PRIx32 " first_pipeline=%016" PRIx64
            " fills=%zu transfers=%zu materialize=%zu present=%zu order=%016" PRIx64
            " simple=%zu simple_pc=%08" PRIx32 " simple_pipeline=%016" PRIx64 "\n",
            Sequence, Namespace, Kind, int(Complete), HostFrame, Resets, Identified,
            Published.size(), Draws, Mismatches,
            Opaque, Candidates, FirstPc, FirstPipeline, Fills, Transfers, Materializations,
            Presents, Order, SimpleGeometry, SimplePc, SimplePipeline);
    }
};

bool SubmitObserved(ShadowSequence& shadow, Fast::Renderer3ds::PicaRenderBackend& backend,
                    const Oot3dPicaVulkanDrawPlan& plan, std::string* error, uint64_t target,
                    const Oot3dPicaVulkanDrawOverrides* overrides,
                    Oot3dPicaVulkanDrawBridgeTiming* timing);
} // namespace Oot3dNativeGame::Hnr
