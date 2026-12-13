#include "hnr_route.h"
#include "fast/renderer3ds/native_world_geometry.h"
#include "hnr_shadow.h"

#include <cassert>
#include <limits>
#include <type_traits>

namespace {
using namespace Oot3dNativeGame::Hnr;
constexpr SequenceKey scope{1, 42, 7, 12};
constexpr EventKey draw{scope, 0, 6, Operation::Draw};
constexpr std::array schedule{draw, EventKey{scope, 1, 6, Operation::Transfer},
                              EventKey{scope, 2, 7, Operation::Fill}};
constexpr Proof proof{{1, 5, 9}, true, true, true};
constexpr Bindings resources{{0x100, 36, 1}, {0x200, 64, 2}, {0x300, 64, 3}};
constexpr NativeDrawPacket packet{
    draw, proof.Allowed, resources, 3, 4, 4,
    {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}, {20,40,60,255}};
static_assert(std::is_trivially_copyable_v<NativeDrawPacket>);

struct Harness {
    SequenceRouter Router{schedule};
    Bindings Live = resources;
    int Prepared = 0, Committed = 0, Original = 0;
    Readiness Ready = Readiness::Ready;
    bool Success = true, Invalidate = false;

    Result Run(EventKey key = draw, const NativeDrawPacket* p = &packet) {
        return Router.Execute(key, p, Live, proof,
            [&](const NativeDrawPacket&) {
                ++Prepared;
                if (Invalidate) Live.Invalidate(0x101, 2);
                return Ready;
            },
            [&](const NativeDrawPacket& native) {
                assert(native.Rgba == packet.Rgba);
                ++Committed;
                return Success;
            },
            [&] { ++Original; return Success; });
    }
};

void TestOrder() {
    Harness h;
    assert(h.Run() == Result::Native);
    assert(!h.Live.Color.Version && !h.Live.Depth.Version && h.Live.Positions.Version);
    assert(!h.Router.Complete());
    // Even a matching candidate may never swallow a transfer (including PPF).
    auto transfer = packet;
    transfer.Event = schedule[1];
    h.Live = resources;
    assert(h.Run(schedule[1], &transfer) == Result::Original);
    assert(h.Run(schedule[2], nullptr) == Result::Original);
    assert(h.Router.Complete() && h.Committed == 1 && h.Original == 2 && h.Prepared == 1);
    assert(h.Run(schedule[2]) == Result::Failed && h.Original == 2);

    Harness duplicate;
    assert(duplicate.Run() == Result::Native);
    assert(duplicate.Run() == Result::Failed && duplicate.Committed == 1);
    assert(duplicate.Run(schedule[1]) == Result::Failed && duplicate.Original == 0);
    Harness skipped;
    assert(skipped.Run(schedule[1]) == Result::Failed && !skipped.Original);
    SequenceRouter stable(schedule);
    Bindings live = resources;
    auto mutablePacket = packet;
    const auto committed = stable.Execute(draw, &mutablePacket, live, proof,
        [&](const auto&) {
            mutablePacket.Rgba[0] = 0;
            return Readiness::Ready;
        },
        [&](const auto& original) { return original.Rgba == packet.Rgba; },
        [] { return false; });
    assert(committed == Result::Native);

    Harness stale;
    auto old = packet;
    ++old.Event.Scope.Generation;
    assert(stale.Run(draw, &old) == Result::Original && !stale.Prepared);
    Harness wrongTarget;
    auto key = draw;
    ++key.Scope.Namespace;
    assert(wrongTarget.Run(key) == Result::Failed && !wrongTarget.Prepared);
}

void TestFailures() {
    Harness miss;
    miss.Ready = Readiness::Unsupported;
    assert(miss.Run() == Result::Original && miss.Original == 1 && !miss.Committed);
    Harness invalidated;
    invalidated.Invalidate = true;
    assert(invalidated.Run() == Result::Original && !invalidated.Committed);
    Harness error;
    error.Ready = Readiness::Error;
    assert(error.Run() == Result::Failed && !error.Original && !error.Committed);
    Harness partial;
    partial.Success = false;
    assert(partial.Run() == Result::Failed && !partial.Original && partial.Committed == 1);
    assert(partial.Run(schedule[1]) == Result::Failed && !partial.Original);
    Harness fallback;
    fallback.Success = false;
    assert(fallback.Run(draw, nullptr) == Result::Failed && fallback.Original == 1);
    assert(fallback.Run() == Result::Failed && !fallback.Prepared);
}

void TestResources() {
    auto b = resources;
    b.Invalidate(0x124, 1);
    assert(b == resources);
    b.Invalidate(0x123, 0xde);
    assert(!b.Positions.Version && !b.Color.Version && b.Depth.Version);
    b = resources;
    b.Invalidate(UINT32_MAX, 2);
    assert(!b.Valid() && !b.Depth.Version);
    b = resources;
    b.Depth.Address = b.Color.Address + 1;
    assert(!b.Valid());
    b = resources;
    ++b.Positions.Version;
    assert(!Eligible(packet, b, proof));
    auto unaligned = packet;
    ++unaligned.Resources.Positions.Address;
    assert(!Eligible(unaligned, unaligned.Resources, proof));
    assert(!Eligible(packet, resources, Proof{}));
    auto bad = packet;
    bad.VertexCount = UINT32_MAX;
    assert(!Eligible(bad, resources, proof));
    bad = packet;
    bad.Width = UINT16_MAX;
    assert(!Eligible(bad, resources, proof));
    bad = packet;
    bad.ModelViewProjection[2] = std::numeric_limits<float>::quiet_NaN();
    assert(!Eligible(bad, resources, proof));
    for (auto flag : {&Proof::StaticOpaque, &Proof::FormatsAndStateMatch, &Proof::SideEffectsPreserved}) {
        auto missing = proof;
        missing.*flag = false;
        assert(!Eligible(packet, resources, missing));
    }
}

void TestShadow() {
    using namespace Fast::Renderer3ds;
    PicaDrawView view{};
    view.SubmissionId = 6;
    view.RenderTargetNamespace = 7;
    view.Composition.Layer = PicaCompositionLayer::OpaqueWorld;
    view.Composition.Provenance = PicaCompositionProvenance::NativeControlFlow;
    view.Composition.SourcePc = 9;
    view.CanonicalPipelineId = 5;
    view.VertexCount = 3;
    view.GeometryIdentityAvailable = true;
    view.DepthTestEnabled = view.DepthWriteEnabled = true;
    view.Blend.Enabled = true; // ONE/ZERO
    view.ColorWriteMask = 15;
    view.FramebufferWidth = view.FramebufferHeight = 4;
    view.FramebufferColorPhysicalAddress = 0x200;
    view.FramebufferDepthPhysicalAddress = 0x300;
    const std::array published{BuildPicaCompositionDrawReference(view)};
    ShadowSequence shadow{4, 7, 0, published};
    shadow.Observe(view);
    assert(!shadow.Matches());
    shadow.Complete = true;
    assert(shadow.Matches() && shadow.Candidates == 1);
    assert(!shadow.SimpleGeometry);
    std::array<uint8_t, 36> positions{};
    PicaVertexBindingView binding{0, 12, false, positions};
    PicaVertexAttributeView attribute{0, 0, PicaVertexFormat::Float, 3, 0};
    view.VertexBindings = {&binding, 1};
    view.VertexAttributes = {&attribute, 1};
    assert(ShadowSequence::HasSimpleGeometry(view));
    binding.Bytes = binding.Bytes.first(35);
    assert(!ShadowSequence::HasSimpleGeometry(view));
    binding.Bytes = positions;
    view.Indexed = true;
    assert(!ShadowSequence::HasSimpleGeometry(view));
    view.Indexed = false;
    view.Blend.DestRgb = NativeBlendFactor::One;
    assert(!ShadowSequence::Candidate(view));
    view.Blend.DestRgb = NativeBlendFactor::Zero;
    view.AlphaTestEnabled = true;
    assert(!ShadowSequence::Candidate(view));
    view.AlphaTestEnabled = false;
    view.Composition.NativeActorGeometry = true;
    assert(!ShadowSequence::Candidate(view));
    ShadowSequence mismatch{5, 7, 0, published};
    mismatch.Observe(view);
    mismatch.Complete = true;
    assert(!mismatch.Matches() && mismatch.Mismatches == 1 && !mismatch.Candidates);
    mismatch.Observe(view);
    assert(mismatch.Mismatches == 2);
}
} // namespace

int main() {
    {
        using namespace Fast::Renderer3ds;
        WorldStream streams[] = {{0, 0, 36, 12}, {1, 36, 12, 4}};
        NativeGeometryBindings bindings;
        assert(bindings.Update(streams) && !bindings.Update(streams));
        assert(bindings.UpdateIndex(0) && !bindings.UpdateIndex(0) && bindings.UpdateIndex(2));
        streams[1].Offset += 4;
        assert(bindings.Update(streams));
        streams[1].Offset -= 4;
        streams[0].Stride = 8;
        assert(bindings.Update(streams));
        streams[0].Stride = 12;
        assert(bindings.Update(streams));
        bindings.Reset();
        assert(bindings.Update(streams) && bindings.UpdateIndex(2));
        NativeWorldGeometry mesh{streams, 54, 48, 3, -1, true};
        assert(mesh.CanEncode());
        mesh.BufferSize = 53;
        assert(!mesh.CanEncode());
        mesh.Indexed = false;
        assert(mesh.CanEncode());
        unsigned calls = 0;
        mesh.ForEachRun([&](auto run) { ++calls; assert(run.size() == 2); });
        assert(calls == 1);
        streams[1].Binding = 2;
        assert(mesh.CanEncode());
        calls = 0;
        mesh.ForEachRun([&](auto run) {
            assert(run.size() == 1 && run.front().Binding == calls * 2);
            ++calls;
        });
        assert(calls == 2);
        streams[1].Binding = 16;
        assert(!mesh.CanEncode());
        streams[1].Binding = 0;
        assert(!mesh.CanEncode());
        streams[1].Binding = 1;
        streams[1].Offset = UINT64_MAX;
        assert(!mesh.CanEncode());
    }
    TestOrder();
    TestFailures();
    TestResources();
    TestShadow();
}
