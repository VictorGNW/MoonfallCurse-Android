#include "fast/renderer3ds/native_draw_state.h"
#include "fast/renderer3ds/pica_replay_profile.h"
#include "fast/backends/gpu_copy_image_pool.h"
#include "fast/backends/pica_pass_stats.h"
#include "fast/extension/gpu_profile_plan.h"

#include "fast/renderer3ds/pica_fragment_lookahead.h"
#include "fast/renderer3ds/pica_direct_material.h"
#include "fast/renderer3ds/pica_preparation_queue.h"
#include "fast/renderer3ds/gpu_memory_residency.h"
#include "fast/renderer3ds/mobile_resource_signals.h"
#include <cassert>
#include <future>
#include <cstdio>

using namespace Fast;
using namespace Fast::Extension;
using Scope = GpuProfileScope;

static void CheckBackgroundPriority() {
    using namespace Fast::Renderer3ds;
    using Priority = PicaPreparationQueue::Priority;
    PicaPreparationQueue queue(1);
    if (!queue.Threads())
        return;
    std::promise<void> started, release, finished;
    auto signal = release.get_future();
    queue.Submit([&] {
        started.set_value();
        signal.wait();
    });
    started.get_future().wait();
    std::vector<int> order;
    queue.Submit([&] { order.push_back(3); }, Priority::Background);
    queue.Submit([&] { order.push_back(1); });
    queue.Submit(
        [&] {
            order.push_back(4);
            finished.set_value();
        },
        Priority::Background);
    queue.Submit([&] { order.push_back(2); });
    auto needed = queue.Submit([&] { order.push_back(0); }, Priority::Background);
    queue.Complete(*needed); // A speculative hint has become mandatory.
    release.set_value();
    finished.get_future().wait();
    queue.Drain();
    assert((order == std::vector<int>{ 0, 1, 2, 3, 4 }));
}

static void CheckResourcePolicy() {
    using namespace Fast::Renderer3ds;
    MobileResourceSignals signals;
    assert(!signals.ThermalLimited() && !signals.ConsumeTrim());
    signals.SetThermalLimited(true);
    signals.RequestTrim();
    signals.RequestTrim();
    assert(signals.ConsumeTrim() && !signals.ConsumeTrim() && signals.ThermalLimited());
    signals.SetThermalLimited(false);
    assert(!signals.ThermalLimited());
    // Compare with the former full scan on every frame, including refreshes
    // and entries inserted while a scan is skipped.
    MaterialSweep sweep;
    std::array<uint64_t, 32> last{};
    std::array<bool, 32> live{};
    unsigned scans = 0;
    for (uint64_t frame = 1; frame < 4000; ++frame) {
        if (sweep.Begin(frame)) {
            ++scans;
            for (size_t i = 0; i < last.size(); ++i)
                if (live[i] && sweep.Expired(frame, last[i]))
                    live[i] = false;
        }
        for (size_t i = 0; i < last.size(); ++i)
            assert(live[i] == (last[i] != 0 && frame <= last[i] + 240));
        if (frame % 13 == 0 || frame % 7 == 0) {
            const auto slot = (frame * 19) % live.size();
            last[slot] = frame;
            live[slot] = true;
        }
    }
    assert(scans < 1000);
}

static void CheckLookahead() {
    using namespace Fast::Renderer3ds;
    struct Job {
        std::shared_ptr<PicaPreparationTask> Task;
        std::string FragmentSource;
        size_t Length = 0;
    };
    PicaPreparationQueue queue(2);
    PicaFragmentLookahead<Job> hints;
    std::promise<void> barrier;
    const auto resume = barrier.get_future().share();
    size_t started = 0;
    auto offer = [&](std::string source) {
        auto identity = IdentifyPicaShaderSource(source);
        hints.Offer(identity, source, [&] {
            ++started;
            auto job = std::make_shared<Job>();
            job->FragmentSource = source;
            job->Task = queue.Submit([job, resume] {
                resume.wait();
                job->Length = job->FragmentSource.size();
            });
            return job;
        });
    };
    for (unsigned i = 0; i < hints.MaxJobs + 2; ++i) offer(std::to_string(i));
    offer("0");
    assert(started == hints.MaxJobs);
    const auto id = IdentifyPicaShaderSource("0");
    assert(!hints.Take(id, "1"));
    const auto zero = hints.Take(id, "0");
    assert(zero && !hints.Take(id, "0"));
    offer("0");
    assert(started == hints.MaxJobs);
    barrier.set_value();
    queue.Complete(*zero->Task);
    assert(zero->Length == 1);
    queue.Drain();
    offer("next");
    offer("another");
    assert(started == hints.MaxJobs + 2);
    hints.Reset();
    queue.Drain();
    assert(!hints.Take(IdentifyPicaShaderSource("next"), "next"));
}

static void CheckMaterials() {
    using Fast::Renderer3ds::PicaDirectMaterial;
    std::array<uint32_t, 0x300> regs{};
    for (const auto base : {0xc8, 0xd0, 0xd8, 0xf0, 0xf8}) regs[base] = 0x000f000f;
    regs[0xc0] = 0x0e300e30;
    regs[0xc2] = 0x10001;
    regs[0xd0] = 0x004f004f;
    regs[0xd2] = 0x10001;
    auto material = PicaDirectMaterial::Decode(regs, 3);
    assert(material.Count == 2 && material.Textures == 3 && material.VertexColor);
    assert(material.Layers[1].Stage == 2);
    assert(!PicaDirectMaterial::Decode(regs, 1).Count);
    regs[0xd0] = 0x003f004f;
    assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    regs[0xd0] = 0x00df00df;
    assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    regs[0xd0] = 0x003f003f;
    regs[0xd4] = 1;
    assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    regs[0xd4] = 0;
    regs[0xd1] = 1;
    assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    regs[0xd1] = 0;
    regs[0xd2] = 0x10004;
    assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    for (unsigned op : {3, 4, 5, 8, 9}) {
        regs[0xd2] = op * 0x10001U;
        regs[0xd0] = 0x054f054f;
        auto fused = PicaDirectMaterial::Decode(regs, 7);
        assert(fused.Count == 2 && fused.Layers[1].Operation == op);
        assert(fused.Textures == (op == 3 || op == 5 ? 3 : 7));
        regs[0xd0] = 0x054f044f;
        if (op == 4 || op >= 8) assert(!PicaDirectMaterial::Decode(regs, 7).Count);
    }
    regs[0xd2] = 0x80008;
    regs[0xd0] = 0x0e440e44;
    const auto overwrite = PicaDirectMaterial::Decode(regs, 7);
    assert(overwrite.Count == 1 && !overwrite.VertexColor && overwrite.Textures == 2);
    assert(!PicaDirectMaterial::Decode({}, 7).Count);
}

static void CheckNativeDrawState() {
    using namespace Fast::Renderer3ds;
    NativeDynamicState state;
    std::array<float, 4> color{};
    auto changes = state.Update(false, true, color, true, 1, true, 0);
    assert(changes.Blend && changes.Stencil && changes.Rate);
    changes = state.Update(true, true, color, true, 1, true, 0);
    assert(!changes.Blend && !changes.Stencil && !changes.Rate);
    color[3] = -0.0f;
    changes = state.Update(true, true, color, true, 1, true, 0);
    assert(changes.Blend && !changes.Stencil && !changes.Rate);
    changes = state.Update(true, true, color, true, 2, true, 1);
    assert(!changes.Blend && changes.Stencil && changes.Rate);
    changes = state.Update(true, false, color, false, 2, false, 1);
    assert(!changes.Blend && !changes.Stencil && !changes.Rate);
    changes = state.Update(true, true, color, true, 2, true, 1);
    assert(changes.Blend && changes.Stencil && changes.Rate);
    changes = state.Update(false, true, color, true, 2, true, 1);
    assert(changes.Blend && changes.Stencil && changes.Rate);

    struct Binding {
        unsigned Image, Format, Usage, Width, Height, MipLevels, Anisotropy;
    };
    const Binding image{1, 2, 3, 4, 5, 6, 1};
    auto other = image;
    other.Anisotropy = 16;
    assert(SameNativeSampledImage(image, other));
    for (auto member : {&Binding::Image, &Binding::Format, &Binding::Usage,
                        &Binding::Width, &Binding::Height, &Binding::MipLevels}) {
        other = image;
        ++(other.*member);
        assert(!SameNativeSampledImage(image, other));
    }
}

static void CheckDescriptorHistory() {
    using enum Renderer3ds::NativeSetScope;
    Renderer3ds::NativeSetHistory<int, int, 31> sets;
    std::array<int, 31> a{}, b{};
    b.back() = 7;
    auto first = sets.Select(Reset, a, 1);
    assert(first.Write && first.Bind && first.Handle == 1);
    auto hit = sets.Select(SamePipeline, a, 2);
    assert(!hit.Write && !hit.Bind && hit.Handle == 1);
    assert(sets.Select(SamePipeline, b, 2).Write);
    auto previous = sets.Select(SamePipeline, a, 3);
    assert(!previous.Write && previous.Bind && previous.Handle == 1);
    assert(sets.Select(SamePipeline, b, 3).Handle == 2);
    a[5] = 1;
    assert(sets.Select(SamePipeline, a, 3).Write);
    assert(sets.Select(Reset, a, 4).Write);
    assert(sets.Select(SamePipeline, b, 5).Write);
    assert(sets.Select(SamePipeline, a, 6, false).Write);
    assert(!sets.Select(SamePipeline, a, 7, false).Bind);

    // A pipeline switch must bind, even for an exact hit. A scope break
    // invalidates both entries, and disabling rebind also covers switches.
    assert(sets.Select(Reset, a, 6).Write);
    auto switched = sets.Select(SharedLayout, a, 7);
    assert(!switched.Write && switched.Bind && switched.Handle == 6);
    assert(sets.Select(SharedLayout, b, 7).Write);
    assert(sets.Select(SharedLayout, a, 8).Handle == 6);
    assert(sets.Select(SharedLayout, a, 8, false).Write);
    assert(sets.Select(SharedLayout, b, 9).Write);
    assert(sets.Select(Reset, b, 10).Write);
    assert(sets.Select(SharedLayout, a, 11).Write);
    for (size_t i = 0; i < a.size(); ++i) {
        auto changed = a;
        ++changed[i];
        assert(sets.Select(Reset, a, 1).Write);
        assert(sets.Select(SharedLayout, changed, 2).Write);
    }
}

int main() {
    CheckDescriptorHistory();
    PicaPassStats<int> scopes;
    scopes.Begin(1, 0, 1);
    for (auto [target, layout, frame] : { std::array{ 1, 0, 1 }, { 1, 1, 1 }, { 2, 0, 1 }, { 1, 0, 2 } }) {
        scopes.End(PicaPassEnd::Upload, 1, 0, 1);
        scopes.Begin(target, layout, frame);
        scopes.Begin(1, 0, 1);
    }
    const auto uploads = scopes.Reasons[static_cast<size_t>(PicaPassEnd::Upload)];
    assert(uploads.Ends == 4 && uploads.Reopens == 1);
    const GpuCopyMapping mapping{9, 12, 13, 100, 108, 24, 16, 32, 0};
    const auto changed = [&](auto member) {
        auto other = mapping;
        ++(other.*member);
        assert(other != mapping);
    };
    changed(&GpuCopyMapping::Namespace);
    changed(&GpuCopyMapping::Completion);
    changed(&GpuCopyMapping::Boundary);
    changed(&GpuCopyMapping::TextureAddress);
    changed(&GpuCopyMapping::ReferenceAddress);
    changed(&GpuCopyMapping::Bytes);
    changed(&GpuCopyMapping::Width);
    changed(&GpuCopyMapping::Height);
    changed(&GpuCopyMapping::Format);
    assert(GpuCopyDisjointCover(8, 8, {{0,0,4,8}, {4,0,4,3}, {4,3,4,5}}));
    assert(!GpuCopyDisjointCover(8, 8, {{0,0,4,8}, {3,0,4,8}})); // equal area with a hole
    assert(!GpuCopyDisjointCover(8, 8, {{0,0,4,8}, {4,0,4,7}}));
    assert(!GpuCopyDisjointCover(8, 8, {{0,0,4,8}, {4,0,~0U,8}}));
    assert(!GpuCopyDisjointCover(8, 8, {{0,0,8,8}, {0,0,0,1}}));
    assert(!GpuCopyDisjointCover(1, 33, std::vector<GpuCopyCoverRect>(33, {0,0,1,1})));
    CheckNativeDrawState();
    CheckBackgroundPriority();
    CheckResourcePolicy();
    CheckLookahead();
    CheckMaterials();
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
    assert(plan.Begin(Scope::Frame));
    Renderer3ds::PicaReplayCopies nativeCopies, visualCopies;
    nativeCopies.AddInterval({ 4, 2, 7, 1 }, { 6, 3, 9, 3 });
    visualCopies.AddInterval({ 6, 3, 9, 3 }, { 6, 4, 10, 4 });
    nativeCopies.AddInterval({ 6, 4, 10, 4 }, { 7, 4, 10, 5 });
    assert(nativeCopies.Captures == 3 && nativeCopies.Derived == 1 && nativeCopies.CaptureHits == 2 &&
           nativeCopies.DeriveHits == 3);
    assert(!visualCopies.Captures && visualCopies.Derived == 1 && visualCopies.CaptureHits == 1);
    assert(plan.Begin(Scope::NativeReplay));
    assert(plan.Begin(Scope::NativePica) && plan.End(Scope::NativePica));
    assert(plan.End(Scope::NativeReplay));
    assert(plan.Begin(Scope::VisualReplay) && plan.End(Scope::VisualReplay));
    assert(plan.End(Scope::Frame));
    const uint64_t replayTicks[] = {0, 30, 1, 20, 2, 10, 18, 29};
    const auto replay = plan.Measure(replayTicks, 255);
    assert(replay.Ticks[static_cast<size_t>(Scope::NativeReplay)] == 19);
    assert(replay.Ticks[static_cast<size_t>(Scope::VisualReplay)] == 11);
    assert(replay.Covered == 8 && replay.Overlap == 0);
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
                    assert(GpuCopyDisjointCover(width, height, {producer, base}));
                    assert(w * h + base.Width * base.Height == width * height);
                    ++splits;
                }
    assert(splits == 2 * (width + height - 2));
    const auto edge = GpuCopyBaseRect(16, 16, {0, 0, 16, 12});
    assert(GpuCopyDisjointCover(16, 16, {edge, {0, 0, 8, 12}, {8, 0, 8, 12}}));
    assert(!GpuCopyDisjointCover(16, 16, {edge, {0, 0, 8, 12}, {7, 0, 8, 12}}));
    const auto band = GpuCopyBaseRect(256, 256, {0, 0, 256, 200});
    assert(band.Y == 200 && band.Height == 56 && band.Width == 256);
    std::puts("Shader lookahead, materials, GPU intervals, wrap, overflow and strip coverage: ok");
}
