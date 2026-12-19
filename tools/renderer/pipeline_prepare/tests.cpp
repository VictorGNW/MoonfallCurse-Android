#include "fast/renderer/pipeline_preparation_job.h"
#include "fast/renderer/preparation_host.h"
#include "fast/renderer3ds/pipeline_cache_flusher.h"
#include "fast/renderer3ds/vulkan_pipeline_cache_store.h"
#include "fast/renderer3ds/pica_vulkan_device_profile.h"
#include "fast/renderer3ds/pica_startup_programs.h"
#include "fast/renderer3ds/title_shader_preparation.h"
#include "fast/extension/pica_nri_pipeline_state.h"
#include "fast/extension/pica_pipeline_preparation.h"
#include "fast/extension/pica_pipeline_history.h"
#include <atomic>
#include <chrono>
#include <thread>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <source_location>

namespace {
void Check(bool ok, std::source_location at = std::source_location::current()) {
    if (!ok) throw std::runtime_error("pipeline preparation contract failed at line " + std::to_string(at.line()));
}
}
int main() {
    using namespace Fast;
    try {
        Check(Renderer3ds::PicaVulkanApplicationInfo().apiVersion == VK_API_VERSION_1_2);
        VkPhysicalDeviceFeatures supported{};
        supported.independentBlend = VK_TRUE;
        supported.geometryShader = VK_TRUE;
        const auto enabled = Renderer3ds::PicaVulkanCoreFeatures(supported, VK_DRIVER_ID_NVIDIA_PROPRIETARY);
        // Geometry shaders back the opt-in PBR seam primitive IDs.
        Check(enabled.independentBlend && enabled.geometryShader && !enabled.shaderInt16);
        VkPhysicalDeviceVulkan12Features supported12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        supported12.timelineSemaphore = VK_TRUE;
        supported12.descriptorIndexing = VK_TRUE;
        supported12.pNext = &supported;
        const auto enabled12 = Renderer3ds::PicaVulkan12Features(supported12);
        Check(enabled12.timelineSemaphore && !enabled12.descriptorIndexing && !enabled12.shaderFloat16 && !enabled12.pNext);
        VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT libraries{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
        VkPhysicalDeviceExtendedDynamicStateFeaturesEXT dynamicState{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT};
        VkPhysicalDeviceFeatures core{};
        libraries.graphicsPipelineLibrary = dynamicState.extendedDynamicState = core.fragmentStoresAndAtomics = VK_TRUE;
        Check(Renderer3ds::PicaPipelineLibrariesSupported(true, libraries, dynamicState, core));
        Check(!Renderer3ds::PicaPipelineLibrariesSupported(false, libraries, dynamicState, core));
        core.fragmentStoresAndAtomics = VK_FALSE;
        Check(!Renderer3ds::PicaPipelineLibrariesSupported(true, libraries, dynamicState, core));
        size_t calls = 0;
        Renderer::PipelinePreparationJob job(5, [&](size_t index, std::string&) { Check(index == calls++); return true; });
        Check(job.Step(2).Prepared == 2);
        Check(!job.Progress().Finished());
        Check(job.Step(2).Prepared == 4);
        Check(job.Step(2).Complete());
        Check(job.Step(3).Prepared == 5 && calls == 5);
        Renderer::PipelinePreparationJob cancelled(3, [](size_t, std::string&) { return true; });
        Check(cancelled.Step(1, [] { return true; }).Cancelled);
        Check(cancelled.Progress().Prepared == 0 && !cancelled.Progress().Complete());
        Renderer::PipelinePreparationJob failure(2, [](size_t i, std::string&) {
            if (i) throw std::runtime_error("driver failure");
            return true;
        });
        Check(failure.Step(8).Failed == 1 && !failure.Progress().Complete());
        Check(failure.Progress().LastError == "driver failure");

        auto path = std::filesystem::temp_directory_path() /
            ("triaevum-cache-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        Renderer3ds::VulkanPipelineCacheHeader identity;
        identity.VendorId = 1; identity.DeviceId = 2; identity.DriverVersion = 3; identity.Uuid[3] = 4;
        const std::vector<uint8_t> bytes{0, 1, 2, 3, 9};
        std::vector<uint8_t> read;
        Check(Renderer3ds::StorePipelineCacheData(path, identity, bytes));
        Check(Renderer3ds::LoadPipelineCacheData(path, identity, read) && read == bytes);
        Check(Renderer3ds::StorePipelineCacheData(path, identity, bytes));
        for (int field = 0; field < 5; ++field) {
            auto changed = identity;
            if (field == 0) ++changed.RendererAbi;
            if (field == 1) ++changed.VendorId;
            if (field == 2) ++changed.DeviceId;
            if (field == 3) ++changed.DriverVersion;
            if (field == 4) ++changed.Uuid[0];
            Check(!Renderer3ds::LoadPipelineCacheData(path, changed, read) && read.empty());
        }
        Check(!Renderer3ds::StorePipelineCacheData(path, identity, {}));
        Check(Renderer3ds::LoadPipelineCacheData(path, identity, read) && read == bytes);
        {
            std::fstream corrupt(path, std::ios::in | std::ios::out | std::ios::binary);
            corrupt.seekp(-1, std::ios::end); corrupt.put('x');
        }
        Check(!Renderer3ds::LoadPipelineCacheData(path, identity, read) && read.empty());
        Check(Renderer3ds::StorePipelineCacheData(path, identity, bytes));
        std::filesystem::resize_file(path, 12);
        Check(!Renderer3ds::LoadPipelineCacheData(path, identity, read));
        {
            // The NRI cache outgrows the plain limit: refused there (the last
            // valid file stays), stored and loaded within the NRI limit.
            const std::vector<uint8_t> large(Renderer3ds::kMaximumPipelineCacheBytes + 1U, 7U);
            Check(Renderer3ds::StorePipelineCacheData(path, identity, bytes));
            Check(!Renderer3ds::StorePipelineCacheData(path, identity, large));
            Check(Renderer3ds::LoadPipelineCacheData(path, identity, read) && read == bytes);
            Check(Renderer3ds::StorePipelineCacheData(path, identity, large, nullptr,
                                                      Renderer3ds::kMaximumNriPipelineCacheBytes));
            Check(!Renderer3ds::LoadPipelineCacheData(path, identity, read));
            Check(Renderer3ds::LoadPipelineCacheData(path, identity, read,
                                                     Renderer3ds::kMaximumNriPipelineCacheBytes) &&
                  read == large);
        }
        {
            // Host-load policy: half the logical cores, bounded, fewer when the
            // driver compiles on a pool of its own; explicit override 1..16.
            Renderer::PreparationWorkerPolicy policy;
            policy.HardwareThreads = 12;
            Check(Renderer::PreparationWorkerCount(policy) == 6);
            policy.DriverCompilesConcurrently = true;
            Check(Renderer::PreparationWorkerCount(policy) == 4);
            policy.DriverCompilesConcurrently = false;
            policy.HardwareThreads = 32;
            Check(Renderer::PreparationWorkerCount(policy) == 8);
            policy.HardwareThreads = 0;
            Check(Renderer::PreparationWorkerCount(policy) == 1);
            policy.HardwareThreads = 3;
            Check(Renderer::PreparationWorkerCount(policy) == 2);
            policy.Environment = "16";
            Check(Renderer::PreparationWorkerCount(policy) == 16);
            for (const char* invalid : {"0", "17", "4x", "-1"}) {
                policy.Environment = invalid;
                bool rejected = false;
                try { Renderer::PreparationWorkerCount(policy); }
                catch (const std::invalid_argument&) { rejected = true; }
                Check(rejected);
            }
            constexpr uint64_t kGiB = 1024ULL * 1024ULL * 1024ULL;
            Check(Renderer::PreparationMemoryReserveBytes(4 * kGiB) == kGiB);
            Check(Renderer::PreparationMemoryReserveBytes(64 * kGiB) == 8 * kGiB);
            Renderer::HostMemory memory;
            Check(!Renderer::ShouldRetirePreparationWorker(memory, 8));  // unknown: never
            memory.Known = true;
            memory.TotalBytes = 16 * kGiB;
            memory.AvailableBytes = kGiB;
            Check(Renderer::ShouldRetirePreparationWorker(memory, 2));
            Check(!Renderer::ShouldRetirePreparationWorker(memory, 1));  // the last worker finishes
            memory.AvailableBytes = 3 * kGiB;
            Check(!Renderer::ShouldRetirePreparationWorker(memory, 8));
            Check(Renderer::QueryHostMemory().Known);

            Check(!Renderer3ds::PipelineCacheFlushDue(0, 100.0, {}));
            Check(!Renderer3ds::PipelineCacheFlushDue(5, 19.9, {}));
            Check(Renderer3ds::PipelineCacheFlushDue(1, 20.0, {}));
            Renderer3ds::PipelineCacheFlushPolicy eight;
            eight.MinimumNewPipelines = 8;
            Check(!Renderer3ds::PipelineCacheFlushDue(7, 100.0, eight));
            Check(Renderer3ds::PipelineCacheFlushDue(8, 20.0, eight));

            // The flusher persists the snapshot through the same atomic store.
            std::atomic<int> snapshots{0};
            Renderer3ds::PipelineCacheFlusher flusher;
            Renderer3ds::PipelineCacheFlushPolicy scheduled;
            scheduled.MinimumNewPipelines = 3;
            scheduled.MinimumIntervalSeconds = 0.05;
            const auto awaitFlush = [&] {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                while (flusher.Stats().Flushes == 0 && std::chrono::steady_clock::now() < deadline)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
                Check(flusher.Stats().Flushes == 1 && flusher.Stats().FlushedBytes == bytes.size());
            };
            flusher.Start(path, identity, Renderer3ds::kMaximumNriPipelineCacheBytes,
                          [&] { ++snapshots; return bytes; }, scheduled);
            Check(flusher.Running() && flusher.Stats().Flushes == 0);
            flusher.Notice(2);
            flusher.Notice(3);
            flusher.Notice(1);  // A stale report cannot put the count below the threshold.
            awaitFlush();
            Check(Renderer3ds::LoadPipelineCacheData(path, identity, read) && read == bytes);
            flusher.Stop();
            Check(!flusher.Running() && snapshots == 1);

            // A startup request bypasses both thresholds. Confirm only after
            // persistence, including when a periodic snapshot was in flight.
            std::atomic<int> confirmed{0};
            Renderer3ds::PipelineCacheFlushPolicy cold;
            cold.MinimumIntervalSeconds = 600;
            cold.MinimumNewPipelines = 16;
            flusher.Start(path, identity, bytes.size(), [&] { return bytes; }, cold);
            flusher.RequestCheckpoint(1, [&] { ++confirmed; });
            awaitFlush();
            flusher.Stop();
            flusher.FinishCheckpoint(true);
            Check(confirmed == 1);

            // With no periodic worker, only a successful final store counts.
            flusher.RequestCheckpoint(1, [&] { ++confirmed; });
            flusher.FinishCheckpoint(false);
            Check(confirmed == 1);
            flusher.RequestCheckpoint(2, [&] { ++confirmed; });
            flusher.FinishCheckpoint(true);
            Check(confirmed == 2);

            // The first report in a second session can equal the last report
            // from the previous session. It still represents new pipelines.
            flusher.Start(path, identity, Renderer3ds::kMaximumNriPipelineCacheBytes,
                          [&] { ++snapshots; return bytes; }, scheduled);
            flusher.Notice(3);
            awaitFlush();
            flusher.Stop();
            Check(snapshots == 2);

            // Reusing the worker starts a fresh creation count. A transient
            // snapshot failure must not require a second creation to recover.
            snapshots = 0;
            Renderer3ds::PipelineCacheFlushPolicy immediate;
            immediate.MinimumIntervalSeconds = 0.05;
            flusher.Start(path, identity, bytes.size(), [&] {
                if (++snapshots == 1) return std::vector<uint8_t>{};
                return bytes;
            }, immediate);
            flusher.RequestCheckpoint(1, [&] { ++confirmed; });
            const auto retryDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
            while (!flusher.Stats().Flushes && std::chrono::steady_clock::now() < retryDeadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            flusher.Stop();
            Check(flusher.Stats().Skipped == 1 && flusher.Stats().Flushes == 1 && snapshots == 2);
            Check(confirmed == 3);

            // An older in-flight write must not acknowledge a newer request.
            snapshots = 0;
            std::atomic<bool> releaseFirst{false};
            flusher.Start(path, identity, bytes.size(), [&] {
                if (++snapshots == 1) {
                    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                    while (!releaseFirst && std::chrono::steady_clock::now() < limit)
                        std::this_thread::yield();
                }
                return bytes;
            }, immediate);
            flusher.Notice(1);
            const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!snapshots && std::chrono::steady_clock::now() < limit)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Check(snapshots == 1);
            flusher.RequestCheckpoint(2, [&] { confirmed = snapshots.load(); });
            releaseFirst = true;
            while (flusher.Stats().Flushes < 2 && std::chrono::steady_clock::now() < limit)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            flusher.Stop();
            Check(confirmed == 2 && snapshots == 2 && flusher.Stats().Flushes == 2);
            Check(Renderer3ds::LoadPipelineCacheData(path, identity, read) && read == bytes);
        }
        std::filesystem::remove(path);

        Renderer3ds::PicaDrawView draw;
        draw.ColorWriteMask = 15;
        draw.DepthWriteEnabled = true;
        draw.DepthCompare = Renderer3ds::PicaCompareFunction::Less;
        auto state = Fast::Extension::BuildPicaNriPipelineState(draw, {}, {}, VK_SAMPLE_COUNT_1_BIT, VK_FORMAT_D32_SFLOAT);
        Check(state.DepthTest && state.DepthWrite && state.DepthCompare == VK_COMPARE_OP_ALWAYS);
        Check(state.Colors[0].colorWriteMask == 15 && state.ColorAttachmentCount == 1);
        draw.DepthTestEnabled = true;
        draw.CullMode = Renderer3ds::NativeCullMode::KeepCounterClockwise;
        draw.FramebufferFlipped = true;
        Fast::Extension::PicaFragmentInstrumentationOutputLayout outputs;
        outputs.WritesOutlineGeometryGuide = true;
        state = Fast::Extension::BuildPicaNriPipelineState(draw, outputs, {Renderer3ds::kAllPicaAuxiliaryOutputs},
                                                VK_SAMPLE_COUNT_1_BIT, VK_FORMAT_D32_SFLOAT);
        Check(state.DepthCompare == VK_COMPARE_OP_LESS && state.CullMode == VK_CULL_MODE_FRONT_BIT);
        Check(state.FrontFace == VK_FRONT_FACE_CLOCKWISE && state.ColorAttachmentCount == 7);
        // The geometry guide's outline channels (R/A); G/B carry the face normal.
        Check(state.Colors[6].colorWriteMask == (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_A_BIT));
        state = Fast::Extension::BuildPicaNriPipelineState(draw, outputs, {Renderer3ds::kAllPicaAuxiliaryOutputs},
                                                VK_SAMPLE_COUNT_1_BIT, VK_FORMAT_D32_SFLOAT, false, true);
        Check(!state.DepthWrite && !state.DepthTest && state.Colors[0].colorWriteMask == 0);
        Check(state.Colors[3].colorWriteMask == VK_COLOR_COMPONENT_A_BIT);
        // Exercise the same manifest-to-NRI lowering used by Forge, not only
        // the live raster-state factory. Synthetic modules never reach a GPU.
        Fast::Extension::PicaGraphicsPipelineManifestEntry recipe;
        recipe.DescriptorSchemaVersion = 3;
        recipe.VertexShaderKey = 1; recipe.FragmentShaderKey = 2;
        recipe.VertexSource = {1, 2, 8}; recipe.FragmentSource = {3, 4, 8};
        recipe.NriFragmentSource = {5, 6, 8}; recipe.NriFragmentAvailable = true;
        recipe.VertexBindings = {{0, 16, false}};
        recipe.VertexAttributes = {{0, 0, ::Oot3d::Renderer::PicaVertexFormat::Float, 4, 0}};
        recipe.Domain = Fast::Extension::PicaGraphicsPipelineDomain::Instrumented;
        recipe.RequestedFeatures = recipe.AppliedFeatures = Fast::Extension::PicaShaderInstrumentationFeature::NormalGuide;
        recipe.AttachmentRequirementsKey = static_cast<uint8_t>(Renderer3ds::kAllPicaAuxiliaryOutputs);
        recipe.ShaderOutputs.SceneDomainTransparentDepthOverlay = true;
        recipe.DepthTestEnabled = recipe.DepthWriteEnabled = true;
        recipe.ColorWriteMask = 15;
        const std::vector<uint32_t> spirv{0x07230203, 0x00010000, 0, 1, 0};
        const std::array binaries{
            Fast::Extension::PicaAotShaderBinary{Fast::Extension::PicaAotShaderStage::Vertex, recipe.VertexSource, spirv},
            Fast::Extension::PicaAotShaderBinary{Fast::Extension::PicaAotShaderStage::NriFragment, recipe.NriFragmentSource, spirv}};
        path += ".o3ps";
        std::string error;
        Check(Fast::Extension::WritePicaAotShaderPack(path, 3, binaries, &error));
        Fast::Extension::PicaAotShaderPack pack;
        Check(pack.Load(path, &error));
        auto prepared = Fast::Extension::ResolvePicaPipelinePreparationItem(recipe, pack, VK_FORMAT_D32_SFLOAT);
        Check(prepared.Descriptor.DepthTest && prepared.Descriptor.DepthWrite &&
              prepared.Descriptor.Colors[0].colorWriteMask == 15);
        // The live replay and Forge must agree on the lowered descriptor.
        auto resident = Extension::BuildPicaPipelinePreparationItem(recipe, VK_FORMAT_D32_SFLOAT, spirv, spirv);
        Check(resident.Descriptor.DepthCompare == prepared.Descriptor.DepthCompare &&
              resident.Descriptor.VertexBindings[0].stride == prepared.Descriptor.VertexBindings[0].stride &&
              resident.Descriptor.VertexAttributes[0].format == prepared.Descriptor.VertexAttributes[0].format);
        bool missingRejected = false;
        try { (void)Extension::BuildPicaPipelinePreparationItem(recipe, VK_FORMAT_D32_SFLOAT, spirv, {}); }
        catch (const std::runtime_error&) { missingRejected = true; }
        Check(missingRejected && !recipe.MatchesPrewarmProfile({}, true) &&
              !recipe.MatchesPrewarmProfile({}, false) &&
              recipe.MatchesPrewarmProfile(recipe.RequestedFeatures, false));
        Extension::PicaPipelineWaitStats waits;
        waits.Record(7, 4, 96);
        waits.Record(7, 100, 800);
        waits.Record(7, 5, 1);
        waits.Record(8, 1, 99);
        Check(waits.FrameMs == 100 && waits.WorstFrame == 7 && waits.MaxFrameMs == 1006 &&
              waits.FramesOver1000 == 1 && waits.FramesOver100 == 2 && waits.Freezes == 0 &&
              waits.Hitches == 3 && waits.SlowDraws == 3 && waits.MaximumCompleteMilliseconds == 900 &&
              waits.ShaderWaitMs == 110 && waits.PipelineWaitMs == 996);
        Extension::PicaReplaySchedule schedule;
        schedule.Reset(3);
        Check(schedule.Take(0) == 0);
        schedule.Defer(0, 0);
        Check(schedule.Take(1) == 1 && schedule.Take(2) == 2);
        schedule.Defer(2, 2);
        Check(!schedule.Due(31) && !schedule.Take(31));
        Check(schedule.Take(32) == 0 && schedule.Take(33) == 2);
        schedule.Defer(2, 33);
        Check(!schedule.Take(152) && schedule.Take(153) == 2);
        schedule.Defer(2, 153);
        Check(!schedule.Take(632) && schedule.Take(633) == 2);
        schedule.Defer(2, 633);
        Check(!schedule.Due(5000) && schedule.Deferred == 4 && schedule.Expired == 1);
        schedule.Reset(0);
        Check(!schedule.Take(0) && !schedule.Expired && !schedule.Deferred);
        schedule.Reset(4);
        Check(!schedule.Take(0, 0) && schedule.Due(0));
        Check(schedule.Take(1, 0b1010) == 1 && schedule.Take(2, 0b1010) == 3);
        Check(!schedule.Take(3, 0b1010));
        Check(schedule.Take(4) == 0 && schedule.Take(5) == 2);
        Check(!schedule.Due(6) && !schedule.Deferred && !schedule.Expired);
        schedule.Reset(4);
        Check(schedule.TakeMatching(4, 0b1011, [](size_t i) { return i == 3; }) == 3);
        Check(schedule.Deferred == 2 && schedule.Take(5) == 2);
        Check(!schedule.Due(33) && schedule.Take(34) == 0 && schedule.Take(35) == 1);
        schedule.Reset(24);
        size_t examined = 0;
        Check(!schedule.TakeMatching(5, UINT32_MAX, [&](size_t) { ++examined; return false; }));
        Check(examined == 24 && schedule.Deferred == 24 && !schedule.Due(34));
        schedule.Reset(999);
        for (size_t i = 0; i < Extension::PicaPipelineHistory::Capacity; ++i) Check(schedule.Take(i) == i);
        Check(!schedule.Take(100));
        Extension::PicaPipelineHistory history;
        const auto historyPath = path.string() + ".slow.json";
        history.Open(historyPath);
        history.Observe(recipe, 15.99);
        auto invalid = recipe;
        invalid.NriFragmentAvailable = false;
        history.Observe(invalid, 1500);
        Check(history.Observed() == 0);
        history.Observe(recipe, 16);
        history.Observe(recipe, 2000);
        Check(history.Observed() == 1);
        for (size_t i = 1; i <= history.Capacity; ++i) {
            auto other = recipe;
            other.FragmentShaderKey += i;
            history.Observe(other, 20 + i);
        }
        Check(history.Observed() == history.Capacity && history.Save());
        history.Open(historyPath);
        Check(history.Prior().size() == history.Capacity && history.Observed() == 0);
        Check(history.Prior().front().StructurallyEquivalent(recipe));
        bool retained = false;
        for (const auto& e : history.Prior()) {
            Check(e.FragmentShaderKey != recipe.FragmentShaderKey + 1);
            if (e.StructurallyEquivalent(recipe)) retained = e.ObservationCount == 2;
        }
        Check(retained && history.Save());
        auto nextSchema = recipe;
        ++nextSchema.DescriptorSchemaVersion;
        history.Observe(nextSchema, 35);
        Check(history.Save());
        history.Open(historyPath);
        Check(history.Prior().size() == 1 && history.Prior()[0].StructurallyEquivalent(nextSchema));
        { std::ofstream corrupt(historyPath); corrupt << "{broken"; }
        history.Open(historyPath);
        Check(history.Prior().empty());
        std::filesystem::resize_file(historyPath, history.MaxBytes + 1);
        history.Open(historyPath);
        Check(history.Prior().empty());
        std::filesystem::remove(historyPath);
        history.Open({});
        history.Observe(recipe, 2000);
        Check(!history.Enabled() && history.Observed() == 0);
        recipe.OutlineOcclusionOnly = true;
        prepared = Fast::Extension::ResolvePicaPipelinePreparationItem(recipe, pack, VK_FORMAT_D32_SFLOAT);
        Check(!prepared.Descriptor.DepthTest && !prepared.Descriptor.DepthWrite &&
              !prepared.Descriptor.StencilTest && prepared.Descriptor.Colors[0].colorWriteMask == 0 &&
              prepared.Descriptor.Colors[3].colorWriteMask == VK_COLOR_COMPONENT_A_BIT);
        std::filesystem::remove(path);
        draw.FragmentOperationMode = 3;
        state = Fast::Extension::BuildPicaNriPipelineState(draw, {}, {}, VK_SAMPLE_COUNT_1_BIT, VK_FORMAT_D32_SFLOAT);
        Check(state.Colors[0].colorWriteMask == 0 && !state.LogicOpEnabled);

        // The cache file the helper writes is the one the title's runtime reads:
        // both name it from the same constant by the same rule. No namespace is
        // the original file, byte for byte; an invalid one names no file.
        Check(Renderer3ds::TitlePipelineCacheFilename(Renderer3ds::kNriPipelineCacheFilename, "") ==
              "nri_pipeline_cache.bin");
        Check(Renderer3ds::TitlePipelineCacheFilename(Renderer3ds::kNriPipelineCacheFilename, "mm3d") ==
              "nri_pipeline_cache.mm3d.bin");
        Check(Renderer3ds::TitlePipelineCacheFilename(Renderer3ds::kNriPipelineCacheFilename, "../mm3d").empty() &&
              Renderer3ds::TitlePipelineCacheFilename(Renderer3ds::kNriPipelineCacheFilename, "MM3D").empty());

        // Startup program parts: one derivation for the renderer and Forge.
        const std::vector<uint32_t> plain{0x07230203, 0x00010000, 0, 1, 0};
        const std::vector<uint32_t> geometry{0x07230203, 0x00010000, 0, 1, 0, (2U << 16U) | 17U, 2U};
        const std::array vertices{Renderer3ds::PicaVertexArtifact{{}, plain},
                                  Renderer3ds::PicaVertexArtifact{{}, geometry}};
        const std::array superset{Renderer3ds::PicaFragmentArtifact{{}, true, geometry},
                                  Renderer3ds::PicaFragmentArtifact{{}, false, plain}};
        const std::array canonical{Renderer3ds::PicaFragmentArtifact{{}, true, plain}};
        Renderer3ds::PicaStartupProgramDevice startupDevice{VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, true};
        auto parts = Renderer3ds::PicaStartupProgramParts(vertices, superset, canonical, startupDevice);
        // Other vertex programs with the canonical base, then the superset
        // (separate samplers only), then the canonical bases.
        Check(parts.size() == 3 && parts[0].Vertex.data() == geometry.data() && parts[0].Fragment.data() == plain.data());
        Check(parts[1].Vertex.data() == plain.data() && parts[1].Fragment.data() == geometry.data());
        Check(parts[2].Fragment.data() == plain.data() && !parts[2].AlphaToCoverage);
        startupDevice.GeometryShaders = false;
        Check(Renderer3ds::PicaStartupProgramParts(vertices, superset, canonical, startupDevice).size() == 2);
        startupDevice.Samples = VK_SAMPLE_COUNT_4_BIT;
        parts = Renderer3ds::PicaStartupProgramParts(vertices, superset, canonical, startupDevice);
        Check(parts.size() == 3 && !parts[1].AlphaToCoverage && parts[2].AlphaToCoverage);
        bool threw = false;
        try { Renderer3ds::PicaStartupProgramParts({}, superset, canonical, startupDevice); }
        catch (const std::runtime_error&) { threw = true; }
        Check(threw);

        // Every item is a valid link: a fragment program reading the temporal
        // inputs (7, 8) takes the vertex variant that writes them, and the
        // vertex parts take a base with the layout's separate samplers.
        const auto module = [](uint32_t storageClass, std::initializer_list<uint32_t> locations) {
            std::vector<uint32_t> words{0x07230203, 0x00010000, 0, 100, 0};
            uint32_t id = 10;
            for (const uint32_t location : locations) words.insert(words.end(), {(4U << 16U) | 71U, id++, 30U, location});
            id = 10;
            for (size_t index = 0; index < locations.size(); ++index)
                words.insert(words.end(), {(4U << 16U) | 59U, 1U, id++, storageClass});
            return words;
        };
        const auto vertexPlain = module(3, {0, 1, 2, 3, 4, 5, 6});
        const auto vertexTemporal = module(3, {0, 1, 2, 3, 4, 5, 6, 7, 8});
        const auto fragmentTemporal = module(1, {0, 1, 2, 7, 8});
        const auto fragmentSurface = module(1, {0, 9, 10});
        const auto fragmentBase = module(1, {0, 1, 2, 3, 4});
        Check(Renderer3ds::SpirvInterfaceLocations(vertexTemporal, 3) == 0x1ffU &&
              Renderer3ds::SpirvInterfaceLocations(vertexTemporal, 1) == 0U);
        Check(!Renderer3ds::PicaStageInterfaceLinks(vertexPlain, fragmentTemporal) &&
              Renderer3ds::PicaStageInterfaceLinks(vertexTemporal, fragmentTemporal));
        const std::array family{Renderer3ds::PicaVertexArtifact{{}, vertexPlain},
                                Renderer3ds::PicaVertexArtifact{{}, vertexTemporal}};
        const std::array effects{Renderer3ds::PicaFragmentArtifact{{}, true, fragmentTemporal},
                                 Renderer3ds::PicaFragmentArtifact{{}, true, fragmentSurface}};
        const std::array bases{Renderer3ds::PicaFragmentArtifact{{}, false, fragmentBase},
                               Renderer3ds::PicaFragmentArtifact{{}, true, fragmentBase}};
        const Renderer3ds::PicaStartupProgramDevice linkDevice{VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, true};
        const auto links = Renderer3ds::PicaStartupProgramParts(family, effects, bases, linkDevice);
        // The temporal vertex variant with the separate base, the temporal
        // effect with it (no variant writes 9 and 10: no item for the surface
        // effect), then the separate base with the plain vertex program.
        Check(links.size() == 3);
        Check(links[0].Vertex.data() == vertexTemporal.data() && links[0].Fragment.data() == bases[1].Spirv.data());
        Check(links[1].Vertex.data() == vertexTemporal.data() && links[1].Fragment.data() == fragmentTemporal.data());
        Check(links[2].Vertex.data() == vertexPlain.data() && links[2].Fragment.data() == bases[1].Spirv.data());
        for (const auto& part : links) Check(Renderer3ds::PicaStageInterfaceLinks(part.Vertex, part.Fragment));
        struct RecordingBridge {
            Renderer3ds::NriPicaGraphicsPipelineDesc Desc;
            Renderer3ds::NriPicaPipelineFactory Factory = Renderer3ds::NriPicaPipelineFactory::Default;
            bool PreparePipeline(const Renderer3ds::NriPicaGraphicsPipelineDesc& desc,
                                 Renderer3ds::NriPicaPipelineFactory factory) {
                Desc = desc; Factory = factory; return true;
            }
        } recording;
        Check(Renderer3ds::PreparePicaStartupProgramPart(recording, parts[2], startupDevice));
        Check(recording.Factory == Renderer3ds::NriPicaPipelineFactory::Libraries &&
              recording.Desc.Samples == VK_SAMPLE_COUNT_4_BIT && recording.Desc.AlphaToCoverage &&
              recording.Desc.DepthStencilFormat == VK_FORMAT_D32_SFLOAT &&
              recording.Desc.ColorAttachmentCount == 1 && recording.Desc.VertexAttributes.size() == 16);
        std::cout << "pipeline preparation: batching, cancellation, failure, cache, raster and startup program contracts passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
