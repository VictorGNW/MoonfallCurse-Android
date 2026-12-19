// Vulkan backend: shader programs, SPIR-V compilation, native PICA AOT and uber programs and
// shader modules.
#ifdef ENABLE_OOT3D_VULKAN
#include "gfx_vulkan_internal.h"
#include "fast/extension/pica_builtin_fragment_families.h"
#include "fast/extension/pica_startup_uber_modules.h"

namespace Fast {

VulkanShaderProgram GfxRenderingAPIVulkan::BuildShaderProgram(uint64_t shaderId0,
                                                              uint64_t shaderId1) {
    CCFeatures features{};
    gfx_cc_get_features(shaderId0, shaderId1, &features);

    VulkanShaderProgram shader{};
    shader.ShaderId0 = shaderId0;
    shader.ShaderId1 = shaderId1;
    shader.NumInputs = static_cast<uint8_t>(features.numInputs);
    shader.UsedTextures[0] = features.usedTextures[0];
    shader.UsedTextures[1] = features.usedTextures[1];
    shader.UsesTexture2 = IsOot3dPicaTexture2Shader(features.shader_id);
    shader.HasAlpha = features.opt_alpha;
    shader.HasFog = features.opt_fog;
    shader.HasGrayscale = features.opt_grayscale;
    shader.NativeShaderId = features.shader_id;

    uint32_t floatOffset = 4;
    for (size_t textureIndex = 0; textureIndex < 2; ++textureIndex) {
        if (!features.usedTextures[textureIndex]) {
            continue;
        }
        shader.TextureCoordinateOffsets[textureIndex] = floatOffset * sizeof(float);
        floatOffset += 2;
        for (size_t axis = 0; axis < 2; ++axis) {
            if (features.clamp[textureIndex][axis]) {
                ++floatOffset;
            }
        }
    }
    if (shader.UsesTexture2) {
        shader.TextureCoordinateOffsets[2] = floatOffset * sizeof(float);
        floatOffset += 2;
    }
    if (features.opt_fog) {
        shader.FogOffset = floatOffset * sizeof(float);
        floatOffset += 4;
    }
    if (features.opt_grayscale) {
        shader.GrayscaleOffset = floatOffset * sizeof(float);
        floatOffset += 4;
    }
    const uint32_t inputComponentCount = features.opt_alpha ? 4 : 3;
    for (int inputIndex = 0; inputIndex < features.numInputs; ++inputIndex) {
        if (static_cast<size_t>(inputIndex) < shader.InputOffsets.size()) {
            shader.InputOffsets[static_cast<size_t>(inputIndex)] = floatOffset * sizeof(float);
        }
        floatOffset += inputComponentCount;
    }
    if (IsOot3dShadow2dShader(features.shader_id)) {
        shader.ShadowCoordinateOffset = floatOffset * sizeof(float);
        floatOffset += 3;
    }
    shader.VertexStride = floatOffset * sizeof(float);
    return shader;
}

std::string GfxRenderingAPIVulkan::BuildVertexShaderSource(const VulkanShaderProgram& shader) const {
    CCFeatures features{};
    gfx_cc_get_features(shader.ShaderId0, shader.ShaderId1, &features);
    return Renderer::BuildCompatibilityVertexShader(features);
}

std::string GfxRenderingAPIVulkan::BuildFragmentShaderSource(uint64_t shaderId0, uint64_t shaderId1) const {
    CCFeatures features{};
    gfx_cc_get_features(shaderId0, shaderId1, &features);
    return Renderer::BuildCompatibilityFragmentShader(features, mSrgbMode);
}

std::vector<uint32_t> GfxRenderingAPIVulkan::CompileShaderSpirv(
    std::string_view source, bool vertexShader, const char* sourceName) {
    const auto stage = vertexShader ? Renderer::SpirvStage::Vertex : Renderer::SpirvStage::Fragment;
    if (const auto artifact = Renderer::FindBuiltinPassShaderSpirv(source, stage, {}, 1); !artifact.empty()) {
        if (mPicaEffectiveShaderInventory.Enabled())
            std::fprintf(stderr, "TRIAEVUM_COMPAT_SHADER_ARTIFACT name=%s\n", sourceName);
        return {artifact.begin(), artifact.end()};
    }
    const auto failures = mCompiledShaderCache.Stats().WriteFailures;
    auto spirv = mCompiledShaderCache.Resolve(source, stage, [&] {
        if (mPicaEffectiveShaderInventory.Enabled())
            std::fprintf(stderr, "TRIAEVUM_RUNTIME_SHADER_COMPILE stage=%s name=%s\n",
                         vertexShader ? "vertex" : "fragment", sourceName);
#if defined(__ANDROID__)
        const auto started = std::chrono::steady_clock::now();
#endif
        auto compiled = Renderer::CompileShadercSpirv(source, stage, sourceName);
#if defined(__ANDROID__)
        const auto elapsed = std::chrono::steady_clock::now() - started;
        if (elapsed >= std::chrono::milliseconds(50))
            std::fprintf(stderr, "TRIAEVUM_SHADER_COMPILE_SLOW ms=%.1f shader=%s\n",
                         std::chrono::duration<double, std::milli>(elapsed).count(), sourceName);
#endif
        // Distinguish actual shaderc work from catalogue misses even when
        // Android kills the process before the shutdown summary.
        const auto total = mRuntimeSpirvCompiles.fetch_add(1, std::memory_order_relaxed) + 1;
        if (total <= 8 || (total & (total - 1)) == 0) {
            const auto id = Renderer3ds::IdentifyPicaShaderSource(source);
            std::fprintf(stderr, "TRIAEVUM_SPIRV_COMPILED total=%llu stage=%s source=%llu bytes=%zu\n",
                         static_cast<unsigned long long>(total), vertexShader ? "vertex" : "fragment",
                         static_cast<unsigned long long>(id.Id), source.size());
        }
        return compiled;
    });
    if (failures == 0 && mCompiledShaderCache.Stats().WriteFailures != 0)
        SPDLOG_WARN("Shader cache persistence unavailable; rendering continues: {}",
                    mCompiledShaderCache.LastWriteError());
    return spirv;
}

void GfxRenderingAPIVulkan::OpenNativePicaHistory() {
    mPipelineReplay = {};
    mNativePicaPreparationCounters = {};
    mNativePicaPreparationSummaryLogged = false;
    const char* option = std::getenv("TRIAEVUM_PIPELINE_HISTORY");
    if ((option && std::string_view(option) == "0") || !mPreparationQueue ||
        mNativePicaPreparationMode != NativePicaPreparationMode::Complete ||
        !Renderer3ds::InstalledTitleShaderPreparation().Prepared ||
        !mNriPicaPipelineBridge.OwnedDrawsEnabled() || mPicaPipelinePrewarmEnabled || mPicaAotShaderStrict)
        return;
    auto path = VulkanPipelineCachePath(true);
    if (path.empty()) return;
    auto& replay = mPipelineReplay;
    path += ".slow-v1.json";
    replay.History.Open(std::move(path));
    replay.Schedule.Reset(replay.History.Prior().size());
    // Pack lookup can read disk. Resolve it here, never from the draw pump.
    size_t i = 0;
    for (const auto& entry : replay.History.Prior()) {
        auto& modules = replay.Resident[i++];
        const auto& f = entry.NriFragmentSource;
        modules.Fragment = Extension::FindPicaBuiltInFragmentSpirv({f.Id, f.SecondaryHash, f.Size}, true);
        if (mPicaAotShaderPack.Loaded() &&
            entry.DescriptorSchemaVersion == mPicaAotShaderPack.DescriptorSchemaVersion()) {
            if (modules.Fragment.empty())
                modules.Fragment = mPicaAotShaderPack.Find(Extension::PicaAotShaderStage::NriFragment, f);
            // A local fragment resolved later can still use the packaged vertex.
            modules.Vertex = mPicaAotShaderPack.Find(Extension::PicaAotShaderStage::Vertex, entry.VertexSource);
        }
    }
    const auto prior = replay.History.Prior();
    using Stage = Renderer::SpirvStage;
    struct Wanted {
        size_t Index;
        Stage Type;
        Renderer3ds::PicaShaderSourceIdentity Source;
    };
    std::vector<Wanted> missing;
    for (size_t j = 0; j < prior.size(); ++j) {
        const auto& f = prior[j].NriFragmentSource;
        if (replay.Resident[j].Fragment.empty())
            missing.push_back({ j, Stage::Fragment, { f.Id, f.SecondaryHash, f.Size } });
        else if (!replay.Resident[j].Vertex.empty())
            replay.ResidentMask |= 1U << j;
    }
    // A built-in fragment can still lack its vertex. Collect both stages
    // before deciding whether the single bounded disk scan is necessary.
    const auto missingFragments = missing.size();
    for (size_t j = 0; j < prior.size(); ++j) {
        const auto& v = prior[j].VertexSource;
        if (replay.Resident[j].Vertex.empty())
            missing.push_back({ j, Stage::Vertex, { v.Id, v.SecondaryHash, v.Size } });
    }
    std::fprintf(stderr, "TRIAEVUM_PIPELINE_REPLAY prior=%zu missing=%zu missing_vertices=%zu\n", prior.size(),
                 missingFragments, missing.size() - missingFragments);
    if (missing.empty() || !mCompiledShaderCache.Enabled())
        return;
    replay.Cached = std::make_shared<PipelineReplay::CachedModules>();
    replay.Lookup = mPreparationQueue->Submit(
        [missing = std::move(missing), out = replay.Cached, directory = VulkanShaderCacheDirectory()] {
            try {
                Renderer::SpirvCache cache;
                cache.Configure(directory, Renderer::ShadercCompilerContract());
                size_t fragments = 0, vertices = 0;
                cache.VisitForPrewarm(
                    [&](Stage stage, size_t n) {
                        const auto& slots = stage == Stage::Vertex ? out->Vertices : out->Fragments;
                        return std::any_of(missing.begin(), missing.end(), [&](const auto& request) {
                            return request.Type == stage && request.Source.Size == n && !slots[request.Index];
                        });
                    },
                    [&](Stage stage, std::string_view source, std::vector<uint32_t> words) {
                        const auto id = Renderer3ds::IdentifyPicaShaderSource(source);
                        auto& slots = stage == Stage::Vertex ? out->Vertices : out->Fragments;
                        std::shared_ptr<const std::vector<uint32_t>> shared;
                        for (const auto& [index, type, expected] : missing) {
                            if (stage != type || id != expected || slots[index])
                                continue;
                            if (!shared)
                                shared = std::make_shared<const std::vector<uint32_t>>(std::move(words));
                            slots[index] = shared;
                            ++(stage == Stage::Vertex ? vertices : fragments);
                        }
                        return fragments + vertices == missing.size();
                    });
                std::fprintf(stderr, "TRIAEVUM_PIPELINE_REPLAY local=%zu local_vertices=%zu\n", fragments, vertices);
            } catch (const std::exception&) {
                // Missing cache entries fall back to ordinary draw-time preparation.
            }
        },
        Renderer3ds::PicaPreparationQueue::Priority::Background);
}

void GfxRenderingAPIVulkan::ConfigureNativePicaAotShaders() {
    const auto directory = VulkanShaderCacheDirectory();
    const auto& contract = Renderer::ShadercCompilerContract();
    mCompiledShaderCache.Configure(directory, contract, 4U * 1024U * 1024U);
    mNriInterop.Shaders().Configure(directory);
    mRuntimeSpirvCompiles = 0;
    const auto contractId = contract.empty() ? 0ULL : Renderer3ds::IdentifyPicaShaderSource(contract).Id;
    std::fprintf(stderr, "TRIAEVUM_SPIRV_CACHE_CONFIG directory=%d compiler=%d enabled=%d contract=%llu\n",
                 int(!directory.empty()), int(!contract.empty()), int(mCompiledShaderCache.Enabled()),
                 static_cast<unsigned long long>(contractId));
    // Alpha shadow casters of the parametric bases (built-in, finite).
    mNriInterop.Shaders().AddArtifacts(Extension::CasterFragmentArtifacts());
    // Alpha shadow casters of specialized programs are title-derived: the
    // corpus carries them as NRI fragments (variant replay, issue #76).
    mNriInterop.Shaders().SetTitleArtifacts(
        [this](std::string_view source, Renderer::SpirvStage stage) -> std::span<const uint32_t> {
            if (stage != Renderer::SpirvStage::Fragment || !mPicaAotShaderPack.Loaded()) return {};
            const auto identity = Extension::IdentifyPicaAotShaderSource(source);
            const auto binary = mPicaAotShaderPack.Find(Extension::PicaAotShaderStage::NriFragment, identity);
            if (!binary.empty()) {
                ++mPicaAotShaderHits;
                std::lock_guard lock(mPicaAotShaderLogMutex);
                mPicaAotShaderHitIdentities.insert(
                    {Extension::PicaAotShaderStage::NriFragment, identity.Id});
            }
            return binary;
        });
    mCompiledShaderCacheSummaryLogged = false;
    if (!mCompiledShaderCache.Enabled())
        SPDLOG_WARN("SPIR-V disk reuse disabled: cache directory or compiler identity unavailable");
    mPicaAotShaderPack.Clear();
    mPicaEffectiveShaderInventory.Clear();
    mPicaPipelineInventory.Clear();
    mPicaPipelineManifest.Clear();
    mPicaPipelinePrewarmedProfiles.clear();
    JoinStartupPreparation();
#if defined(__ANDROID__)
    mDriverWarmupPending = true;
#endif
    if (mPreparationQueue) mPreparationQueue->Drain();
    mPicaAotShaderMissesLogged.clear();
    mPicaAotShaderHitIdentities.clear();
    mPicaAotShaderHits = 0;
    mNativeFragmentArtifactHits = 0;
    mNativeVertexArtifactHits = 0;
    mPicaAotShaderMisses = 0;
    mNativeFragmentArtifactMisses = 0;
    mPicaAotShaderSummaryLogged = false;
    mPicaPipelinePrewarmSummaryLogged = false;
    mPicaPipelinePrewarmCreated = 0U;
    mPicaPipelinePrewarmReused = 0U;
    mPicaPipelinePrewarmSkipped = 0U;
    const char* strict = std::getenv("OOT3D_PICA_AOT_SHADER_STRICT");
    mPicaAotShaderStrict =
        strict != nullptr && std::string_view(strict) == "1";
    const char* prewarm = std::getenv("OOT3D_PICA_PIPELINE_PREWARM");
    mPicaPipelinePrewarmEnabled =
        prewarm != nullptr && std::string_view(prewarm) == "1";

    if (const char* path = std::getenv("OOT3D_PICA_AOT_SHADER_PACK");
        path != nullptr && path[0] != '\0') {
        std::string error;
        if (!mPicaAotShaderPack.Load(path, &error)) {
            throw std::runtime_error(
                "could not load native PICA AOT shader pack: " + error);
        }
        SPDLOG_INFO(
            "Native PICA AOT shader pack loaded: {} entries, schema {}, {}",
            mPicaAotShaderPack.EntryCount(),
            mPicaAotShaderPack.DescriptorSchemaVersion(),
            mPicaAotShaderPack.Path().string());
    } else if (mPicaAotShaderStrict) {
        throw std::runtime_error(
            "OOT3D_PICA_AOT_SHADER_STRICT requires "
            "OOT3D_PICA_AOT_SHADER_PACK");
    }

    if (const char* path =
            std::getenv("OOT3D_PICA_EFFECTIVE_SHADER_INVENTORY");
        path != nullptr && path[0] != '\0') {
        std::string error;
        if (!mPicaEffectiveShaderInventory.Configure(path, &error)) {
            throw std::runtime_error(
                "could not configure native PICA shader inventory: " +
                error);
        }
        SPDLOG_INFO("Native PICA effective shader inventory enabled: {}",
                    mPicaEffectiveShaderInventory.Path().string());
    }
    if (const char* path = std::getenv("OOT3D_PICA_VARIANT_REQUESTS"); path != nullptr && path[0] != '\0') {
        std::string error;
        if (!mPicaVariantRequestRecorder.Configure(path, &error))
            throw std::runtime_error("could not configure native PICA variant requests: " + error);
        SPDLOG_INFO("Native PICA variant request recording enabled: {}", path);
    }
    if (const char* path =
            std::getenv("OOT3D_PICA_PIPELINE_INVENTORY");
        path != nullptr && path[0] != '\0') {
        std::string error;
        if (!mPicaPipelineInventory.Configure(path, &error)) {
            throw std::runtime_error(
                "could not configure native PICA pipeline inventory: " +
                error);
        }
        SPDLOG_INFO("Native PICA pipeline inventory enabled: {}",
                    mPicaPipelineInventory.Path().string());
    }
    if (const char* path =
            std::getenv("OOT3D_PICA_PIPELINE_MANIFEST");
        path != nullptr && path[0] != '\0') {
        std::string error;
        if (!mPicaPipelineManifest.Load(path, &error)) {
            throw std::runtime_error(
                "could not load native PICA pipeline manifest: " + error);
        }
        if (mPicaAotShaderPack.Loaded() &&
            mPicaPipelineManifest.DescriptorSchemaVersion() !=
                mPicaAotShaderPack.DescriptorSchemaVersion()) {
            throw std::runtime_error(
                "native PICA pipeline manifest and AOT shader pack use "
                "different descriptor schemas");
        }
        SPDLOG_INFO(
            "Native PICA pipeline manifest loaded: {} entries, schema {}, {}",
            mPicaPipelineManifest.Entries().size(),
            mPicaPipelineManifest.DescriptorSchemaVersion(),
            mPicaPipelineManifest.Path().string());
    }
    if (mPicaPipelinePrewarmEnabled &&
        (!mPicaPipelineManifest.Loaded() ||
         !mPicaAotShaderPack.Loaded())) {
        throw std::runtime_error(
            "OOT3D_PICA_PIPELINE_PREWARM requires both a pipeline manifest "
            "and an AOT shader pack");
    }
}

void GfxRenderingAPIVulkan::FinishNativePicaAotShaders() {
    const auto& cache = mCompiledShaderCache.Stats();
    const auto passes = mNriInterop.Shaders().Stats();
    if ((cache.Requests || passes.Requests || mNriInterop.Shaders().BuiltinArtifactHits() ||
         mPicaAotShaderPack.Loaded()) && !mCompiledShaderCacheSummaryLogged) {
        std::fprintf(stderr, "TRIAEVUM_BUILTIN_PASS_ARTIFACTS hits=%llu title_hits=%llu\n",
                     static_cast<unsigned long long>(mNriInterop.Shaders().BuiltinArtifactHits()),
                     static_cast<unsigned long long>(mNriInterop.Shaders().TitleArtifactHits()));
        std::fprintf(stderr,
            "TRIAEVUM_PASS_SHADER_CACHE requests=%llu hits=%llu compiled=%llu compile_failed=%llu "
            "writes=%llu write_failed=%llu compile_ms=%.3f enabled=%d\n",
            static_cast<unsigned long long>(passes.Requests), static_cast<unsigned long long>(passes.Hits),
            static_cast<unsigned long long>(passes.Compilations), static_cast<unsigned long long>(passes.CompilationFailures),
            static_cast<unsigned long long>(passes.Writes), static_cast<unsigned long long>(passes.WriteFailures),
            passes.CompileNanoseconds / 1e6, mNriInterop.Shaders().Enabled() ? 1 : 0);
        std::fprintf(stderr,
            "TRIAEVUM_SPIRV_CACHE requests=%llu hits=%llu misses=%llu rejected=%llu "
            "compiled=%llu compile_failed=%llu writes=%llu write_failed=%llu "
            "compile_ms=%.3f read_ms=%.3f write_ms=%.3f enabled=%d\n",
            static_cast<unsigned long long>(cache.Requests), static_cast<unsigned long long>(cache.Hits),
            static_cast<unsigned long long>(cache.Misses), static_cast<unsigned long long>(cache.Rejected),
            static_cast<unsigned long long>(cache.Compilations), static_cast<unsigned long long>(cache.CompilationFailures),
            static_cast<unsigned long long>(cache.Writes), static_cast<unsigned long long>(cache.WriteFailures),
            cache.CompileNanoseconds / 1e6, cache.ReadNanoseconds / 1e6, cache.WriteNanoseconds / 1e6,
            mCompiledShaderCache.Enabled() ? 1 : 0);
        std::fprintf(stderr, "TRIAEVUM_SHADER_REUSE spirv_joined=%llu pass_joined=%llu pass_rejected=%llu memory_hits=%llu\n",
                     static_cast<unsigned long long>(cache.Coalesced),
                     static_cast<unsigned long long>(passes.Coalesced),
                     static_cast<unsigned long long>(passes.Rejected), static_cast<unsigned long long>(cache.MemoryHits));
        const auto audit = Fast::Renderer::ShadercCompilationAudit();
        std::fprintf(stderr, "TRIAEVUM_SHADERC_AUDIT calls=%llu compile_ms=%.3f\n",
                     static_cast<unsigned long long>(audit.Calls), audit.Nanoseconds / 1e6);
        mCompiledShaderCacheSummaryLogged = true;
    }
    if (mPicaEffectiveShaderInventory.Enabled()) {
        std::string error;
        if (!mPicaEffectiveShaderInventory.Finish(&error)) {
            SPDLOG_WARN("Native PICA shader inventory was not written: {}",
                        error);
        } else {
            SPDLOG_INFO(
                "Native PICA effective shader inventory wrote {} modules to {}",
                mPicaEffectiveShaderInventory.EntryCount(),
                mPicaEffectiveShaderInventory.Path().string());
            std::fprintf(
                stderr,
                "OOT3D_PICA_EFFECTIVE_SHADER_INVENTORY modules=%zu path=%s\n",
                mPicaEffectiveShaderInventory.EntryCount(),
                mPicaEffectiveShaderInventory.Path().string().c_str());
        }
    }
    if (mPicaPipelineInventory.Enabled()) {
        std::string error;
        if (!mPicaPipelineInventory.Finish(&error)) {
            SPDLOG_WARN("Native PICA pipeline inventory was not written: {}",
                        error);
        } else {
            SPDLOG_INFO(
                "Native PICA pipeline inventory wrote {} pipelines to {}",
                mPicaPipelineInventory.EntryCount(),
                mPicaPipelineInventory.Path().string());
            std::fprintf(
                stderr,
                "OOT3D_PICA_PIPELINE_INVENTORY pipelines=%zu path=%s\n",
                mPicaPipelineInventory.EntryCount(),
                mPicaPipelineInventory.Path().string().c_str());
        }
    }
    if (mPicaPipelinePrewarmEnabled &&
        !mPicaPipelinePrewarmSummaryLogged) {
        SPDLOG_INFO(
            "Native PICA pipeline prewarm: {} created, {} reused, {} skipped",
            mPicaPipelinePrewarmCreated, mPicaPipelinePrewarmReused,
            mPicaPipelinePrewarmSkipped);
        std::fprintf(
            stderr,
            "OOT3D_PICA_PIPELINE_PREWARM created=%llu reused=%llu "
            "skipped=%llu profiles=%zu\n",
            static_cast<unsigned long long>(mPicaPipelinePrewarmCreated),
            static_cast<unsigned long long>(mPicaPipelinePrewarmReused),
            static_cast<unsigned long long>(mPicaPipelinePrewarmSkipped),
            mPicaPipelinePrewarmedProfiles.size());
        mPicaPipelinePrewarmSummaryLogged = true;
    }
    if (!mPicaAotShaderSummaryLogged &&
        (mNativeVertexArtifactHits != 0U || mNativeFragmentArtifactHits != 0U || mPicaAotShaderPack.Loaded() || mPicaAotShaderHits != 0U ||
         mPicaAotShaderMisses != 0U || mNativeFragmentArtifactMisses != 0U)) {
        SPDLOG_INFO("Native PICA AOT shader resolution: {} hits, {} misses",
                    mPicaAotShaderHits.load(), mPicaAotShaderMisses.load());
        size_t uniqueHits = 0, uniqueMisses = 0;
        {
            std::lock_guard lock(mPicaAotShaderLogMutex);
            uniqueHits = mPicaAotShaderHitIdentities.size();
            uniqueMisses = mPicaAotShaderMissesLogged.size();
        }
        std::fprintf(stderr,
                     "OOT3D_PICA_AOT_SHADER_RESOLUTION hits=%llu misses=%llu "
                     "strict=%u entries=%zu unique_hits=%zu unique_misses=%zu\n",
                     static_cast<unsigned long long>(mPicaAotShaderHits),
                     static_cast<unsigned long long>(mPicaAotShaderMisses),
                     mPicaAotShaderStrict ? 1U : 0U,
                     mPicaAotShaderPack.EntryCount(), uniqueHits, uniqueMisses);
        mPicaAotShaderSummaryLogged = true;
        std::fprintf(stderr, "TRIAEVUM_NATIVE_FRAGMENT_ARTIFACTS hits=%llu misses=%llu modules=%zu\n",
                     static_cast<unsigned long long>(mNativeFragmentArtifactHits),
                     static_cast<unsigned long long>(mNativeFragmentArtifactMisses),
                     Renderer3ds::NativeFragmentArtifacts().size() +
                         Extension::TemporalFragmentArtifacts().size() +
                         Extension::ToonFragmentArtifacts().size());
        std::fprintf(stderr, "TRIAEVUM_NATIVE_VERTEX_ARTIFACTS hits=%llu\n",
                     static_cast<unsigned long long>(mNativeVertexArtifactHits));
        std::fprintf(stderr, "TRIAEVUM_NATIVE_PROGRAM_OWNERS canonical=%zu instrumented=%zu uber=%zu\n",
                     mCanonicalNativePicaShaders.size(), mInstrumentedNativePicaShaders.size(),
                     mUberNativePicaShaders.size());
    }
    if (mPreparationQueue && !mNativePicaPreparationSummaryLogged) {
        mNativePicaPreparationSummaryLogged = true;
        const auto& counters = mNativePicaPreparationCounters;
        const auto bridge = mNriPicaPipelineBridge.PipelineStatistics();
        auto& replay = mPipelineReplay;
        if (replay.Pending) {
            // Shutdown drained the worker queue. Account for the final request
            // even if there was no subsequent frame to poll it.
            const auto state = mNriPicaPipelineBridge.PollOwnedPipeline(replay.Pending);
            replay.Ready += state == Extension::NriPicaPipelineRequest::Ready;
            replay.Failed += state == Extension::NriPicaPipelineRequest::Failed;
            mNriPicaPipelineBridge.ForgetOwned(replay.Pending);
            replay.Pending = {};
        }
        // Shutdown drains workers. Reuse a successful checkpoint only if no
        // subsequent observation changed its snapshot.
        const bool saved = (!replay.Dirty && replay.Checkpoint && replay.Checkpoint->Done() && replay.CheckpointSaved &&
                            *replay.CheckpointSaved) ||
                           replay.History.Save();
        std::fprintf(stderr, "TRIAEVUM_FRAGMENT_LOOKAHEAD started=%llu used=%llu ready_on_draw=%llu\n",
                     static_cast<unsigned long long>(counters.LookaheadStarted),
                     static_cast<unsigned long long>(counters.LookaheadUsed),
                     static_cast<unsigned long long>(counters.LookaheadReady));
        const auto& waits = counters.Waits;
        std::fprintf(
            stderr,
            "TRIAEVUM_PIPELINE_WAITS shader_ms=%.3f pipeline_ms=%.3f max_shader_ms=%.3f max_pipeline_ms=%.3f "
            "max_frame_wait_ms=%.3f worst_frame=%llu frames_over100=%llu frames_over1000=%llu "
            "over16=%llu over100=%llu over1000=%llu history=%d loaded=%zu requested=%zu ready=%zu "
            "failed=%zu observed=%zu save_failed=%d deferred=%zu expired=%zu missing=%zu invalid=%zu\n",
            waits.ShaderWaitMs, waits.PipelineWaitMs, waits.MaxShaderWaitMs, waits.MaxPipelineWaitMs, waits.MaxFrameMs,
            static_cast<unsigned long long>(waits.WorstFrame), static_cast<unsigned long long>(waits.FramesOver100),
            static_cast<unsigned long long>(waits.FramesOver1000), static_cast<unsigned long long>(waits.SlowDraws),
            static_cast<unsigned long long>(waits.Hitches), static_cast<unsigned long long>(waits.Freezes),
            int(replay.History.Enabled()), replay.History.Prior().size(), replay.Requested, replay.Ready, replay.Failed,
            replay.History.Observed(), int(!saved), replay.Schedule.Deferred, replay.Schedule.Expired, replay.Missing,
            replay.Invalid);
        std::fprintf(stderr,
                     "TRIAEVUM_HYBRID_PREPARATION specialized_draws=%llu uber_draws=%llu completed_draws=%llu "
                     "complete_ms=%.3f max_complete_ms=%.3f program_tasks=%llu uber_programs=%llu "
                     "uber_unavailable=%llu/%llu/%llu/%llu/%llu/%llu pipeline_tasks=%llu pipeline_created=%llu "
                     "pipeline_completions=%llu pending=%zu uber_acquire_ms=%.3f max_uber_acquire_ms=%.3f "
                     "uber_effects=surface:%llu,pbr:%llu,relief:%llu,toon:%llu reproducible=%d\n",
                     static_cast<unsigned long long>(counters.SpecializedDraws),
                     static_cast<unsigned long long>(counters.UberDraws),
                     static_cast<unsigned long long>(counters.CompletedDraws), waits.ShaderWaitMs + waits.PipelineWaitMs,
                     waits.MaximumCompleteMilliseconds, static_cast<unsigned long long>(counters.ProgramTasks),
                     static_cast<unsigned long long>(counters.UberPrograms),
                     static_cast<unsigned long long>(counters.UberUnavailable[0]),
                     static_cast<unsigned long long>(counters.UberUnavailable[1]),
                     static_cast<unsigned long long>(counters.UberUnavailable[2]),
                     static_cast<unsigned long long>(counters.UberUnavailable[3]),
                     static_cast<unsigned long long>(counters.UberUnavailable[4]),
                     static_cast<unsigned long long>(counters.UberUnavailable[5]),
                     static_cast<unsigned long long>(bridge.BackgroundRequests),
                     static_cast<unsigned long long>(bridge.BackgroundCreated),
                     static_cast<unsigned long long>(bridge.BackgroundCompletions), mPreparationQueue->Pending(),
                     counters.UberAcquireMilliseconds, counters.MaximumUberAcquireMilliseconds,
                     static_cast<unsigned long long>(counters.UberSurfaceDraws),
                     static_cast<unsigned long long>(counters.UberPbrDraws),
                     static_cast<unsigned long long>(counters.UberReliefDraws),
                     static_cast<unsigned long long>(counters.UberToonDraws),
                     mFrameReproducibleProgramSelection ? 1 : 0);
    }
}

std::vector<uint32_t>
GfxRenderingAPIVulkan::ResolveNativePicaShaderSpirv(
    std::string_view source, Extension::PicaAotShaderStage stage,
    bool vertexShader, const char* sourceName) {
    const bool fragmentArtifact = !vertexShader && (stage == Extension::PicaAotShaderStage::Fragment ||
                                                    stage == Extension::PicaAotShaderStage::NriFragment);
    Renderer3ds::PicaShaderSourceIdentity sourceIdentity{};
    if (fragmentArtifact) {
        sourceIdentity = Renderer3ds::IdentifyPicaShaderSource(source);
        // The same order device preparation resolves (Forge's prepared pipelines).
        const auto artifact = Extension::FindPicaBuiltInFragmentSpirv(
            sourceIdentity, stage == Extension::PicaAotShaderStage::NriFragment);
        if (!artifact.empty()) {
            ++mNativeFragmentArtifactHits;
            return {artifact.begin(), artifact.end()};
        }
        // The title pack or the disk cache may still satisfy this request.
        // Count it without synchronously logging each lookup on the render path.
        ++mNativeFragmentArtifactMisses;
    }
    if (!mPicaAotShaderPack.Loaded()) {
        return CompileShaderSpirv(source, vertexShader, sourceName);
    }
    if (!fragmentArtifact) sourceIdentity = Renderer3ds::IdentifyPicaShaderSource(source);
    const Extension::PicaAotShaderSourceIdentity identity{
        sourceIdentity.Id, sourceIdentity.SecondaryHash, sourceIdentity.Size};
    const auto binary = mPicaAotShaderPack.Find(stage, identity);
    if (!binary.empty()) {
        ++mPicaAotShaderHits;
        {
            std::lock_guard lock(mPicaAotShaderLogMutex);
            mPicaAotShaderHitIdentities.insert({stage, identity.Id});
        }
        return {binary.begin(), binary.end()};
    }

    ++mPicaAotShaderMisses;
    bool firstMiss = false;
    {
        std::lock_guard lock(mPicaAotShaderLogMutex);
        firstMiss = mPicaAotShaderMissesLogged.insert({stage, identity.Id}).second;
    }
    if (firstMiss) {
        SPDLOG_WARN(
            "Native PICA AOT shader miss: stage={}, source={}, name={}",
            Extension::PicaAotShaderStageName(stage),
            Extension::FormatPicaAotShaderId(identity.Id), sourceName);
    }
    if (mPicaAotShaderStrict) {
        throw std::runtime_error(
            "native PICA AOT shader pack has no " +
            std::string(Extension::PicaAotShaderStageName(stage)) +
            " module for " + Extension::FormatPicaAotShaderId(identity.Id));
    }
    return CompileShaderSpirv(source, vertexShader,
                              sourceName);
}

GfxRenderingAPIVulkan::NativePicaShaderProgram* GfxRenderingAPIVulkan::ResolveUberNativePicaProgram(
    const Extension::PicaShaderPipelineResult& variant, const GfxNativePicaDrawView& draw,
    NativePicaUberUnavailable& reason) {
    // variant is the specialized program's: the always-available program
    // executes its decisions on the parametric base of the draw's pair.
    const auto& base = draw.UberFragmentShaderSourceIdentity;
    const auto key = std::make_pair(
        Renderer3ds::BuildPicaShaderModuleIdentity(
            variant.VertexShaderSourceIdentity, variant.FragmentShaderSourceIdentity,
            draw.CanonicalDescriptorSchemaVersion, true, variant.FragmentOutputs),
        std::make_tuple(base.Id, base.SecondaryHash, base.Size));
    auto found = mUberNativePicaShaders.find(key);
    if (found == mUberNativePicaShaders.end()) {
        // Built-in artifacts only: an always-available program never compiles.
        NativePicaShaderProgram shader;
        shader.Available = false;
        shader.VertexSource = Extension::IdentifyPicaAotShaderSource(variant.VertexShaderSource);
        shader.FragmentSource = Extension::IdentifyPicaAotShaderSource(draw.UberFragmentShaderSource);
        shader.FragmentOutputs = variant.FragmentOutputs;
        const auto vertex = Renderer3ds::FindPicaVertexArtifact(draw.VertexArtifacts, variant.VertexShaderSource);
        const bool fragmentInstrumented =
            (static_cast<uint32_t>(variant.AppliedFeatures) &
             ~static_cast<uint32_t>(Extension::PicaShaderInstrumentationFeature::TemporalVertex)) != 0U;
        // Effects compose as data in the superset program of the parametric
        // base: one program per structural configuration and vertex interface.
        const auto supersetRequest = Extension::WithPicaUberLightingPolicy({
            draw.UberFragmentShaderSource, draw.UberFragmentShaderHooks, variant.TemporalVertexApplied,
            variant.SurfaceVertexApplied, variant.SurfaceVertexApplied && mPbrSeamsAvailable}, variant.Decisions);
        const bool superset = fragmentInstrumented &&
            Extension::PicaUberEffectSupports(variant.Decisions, supersetRequest);
        std::span<const uint32_t> fragment;
        bool nriApplied = false;
        if (superset) {
            const auto artifactKey = std::make_tuple(base.Id, base.SecondaryHash, base.Size,
                Extension::PicaUberEffectVariantKey(supersetRequest));
            auto artifact = mUberSupersetArtifacts.find(artifactKey);
            if (artifact == mUberSupersetArtifacts.end()) {
                const auto composed = Extension::BuildPicaNriFragmentShaderVariant(
                    Extension::BuildPicaUberEffectProgram(supersetRequest));
                UberSupersetArtifact entry;
                entry.NriApplied = composed.Applied;
                if (composed.Applied) {
                    entry.Fragment = Renderer3ds::FindPicaFragmentArtifact(
                        Extension::UberFragmentArtifacts(), composed.Source, true);
                    entry.NriSource = Extension::IdentifyPicaAotShaderSource(composed.Source);
                    // Opt-in session record of the uber modules draws request,
                    // keyed as their pack entries (a title's startup list).
                    if (!entry.Fragment.empty())
                        if (auto* recorder = Extension::PicaUberModuleRecorder::FromEnvironment())
                            recorder->Record(Renderer3ds::IdentifyPicaShaderSource(composed.Source));
                }
                artifact = mUberSupersetArtifacts.emplace(artifactKey, entry).first;
            }
            nriApplied = artifact->second.NriApplied;
            fragment = artifact->second.Fragment;
            shader.EffectBlock = true;
            shader.DeclaredOutputs = static_cast<uint8_t>(variant.Decisions.Outputs | 1U);
            shader.NriFragmentSource = artifact->second.NriSource;
        } else if (!fragmentInstrumented) {
            // The canonical parametric base.
            const auto nri = Extension::BuildPicaNriFragmentShaderVariant(std::string(draw.UberFragmentShaderSource));
            nriApplied = nri.Applied;
            if (nri.Applied) {
                fragment = Renderer3ds::FindPicaFragmentArtifact(Renderer3ds::NativeFragmentArtifacts(), nri.Source, true);
                shader.NriFragmentSource = Extension::IdentifyPicaAotShaderSource(nri.Source);
            }
        }
        auto unavailable = NativePicaUberUnavailable::Count;
        if (fragmentInstrumented && !superset) unavailable = NativePicaUberUnavailable::EffectNotCovered;
        else if (vertex.Spirv.empty()) unavailable = NativePicaUberUnavailable::VertexNotBuiltIn;
        else if (!nriApplied) unavailable = NativePicaUberUnavailable::NoNriContract;
        else if (fragment.empty()) unavailable = NativePicaUberUnavailable::FragmentNotBuiltIn;
        if (unavailable == NativePicaUberUnavailable::Count) {
            shader.NriVertexSpirv.assign(vertex.Spirv.begin(), vertex.Spirv.end());
            shader.NriFragmentSpirv.assign(fragment.begin(), fragment.end());
            shader.NriDescriptorContract = true;
            shader.Available = true;
            ++mNativePicaPreparationCounters.UberPrograms;
        } else {
            shader.UnavailableReason = static_cast<uint8_t>(unavailable);
            static const bool uberDiagnostics = [] {
                const char* value = std::getenv("TRIAEVUM_UBER_DIAGNOSTICS");
                return value != nullptr && std::string_view(value) == "1";
            }();
            if (uberDiagnostics)
                std::fprintf(stderr, "TRIAEVUM_UBER_UNAVAILABLE reason=%u features=%08x bits=%08x vertex=%llu fragment=%llu bytes=%zu\n",
                    static_cast<unsigned>(unavailable), static_cast<unsigned>(variant.AppliedFeatures),
                    static_cast<unsigned>(variant.Decisions.Bits),
                    static_cast<unsigned long long>(variant.VertexShaderSourceIdentity.Id),
                    static_cast<unsigned long long>(variant.FragmentShaderSourceIdentity.Id),
                    variant.FragmentShaderSource.size());
        }
        found = mUberNativePicaShaders.emplace(key, std::move(shader)).first;
    }
    if (!found->second.Available) {
        reason = static_cast<NativePicaUberUnavailable>(found->second.UnavailableReason);
        return nullptr;
    }
    return &found->second;
}

VkShaderModule GfxRenderingAPIVulkan::CreateShaderModuleFromSpirv(
    std::span<const uint32_t> spirv) {
    if (spirv.empty() || spirv.front() != kSpirvMagic) {
        throw std::runtime_error("native PICA SPIR-V module is invalid");
    }
    VkShaderModuleCreateInfo moduleInfo{
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    moduleInfo.codeSize = spirv.size_bytes();
    moduleInfo.pCode = spirv.data();
    VkShaderModule module = VK_NULL_HANDLE;
    CheckVk(vkCreateShaderModule(mDevice, &moduleInfo, nullptr, &module),
            "vkCreateShaderModule");
    return module;
}

VkShaderModule GfxRenderingAPIVulkan::CompileShaderModule(
    const std::string& source, bool vertexShader, const char* sourceName,
    std::vector<uint32_t>* spirvOutput) {
    std::vector<uint32_t> spirv =
        CompileShaderSpirv(source, vertexShader, sourceName);
    const VkShaderModule module = CreateShaderModuleFromSpirv(spirv);
    if (spirvOutput != nullptr)
        *spirvOutput = std::move(spirv);
    return module;
}

void GfxRenderingAPIVulkan::CreateShaderResources() {
    std::array<VkDescriptorSetLayoutBinding, 5> bindings{};
    for (uint32_t binding = 0; binding < 4; ++binding) {
        bindings[binding].binding = binding;
        bindings[binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[binding].descriptorCount = 1;
        bindings[binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[4].binding = 4;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
    bindings[4].descriptorCount = 1;
    bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo descriptorLayoutInfo{
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO
    };
    descriptorLayoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    descriptorLayoutInfo.pBindings = bindings.data();
    CheckVk(vkCreateDescriptorSetLayout(mDevice, &descriptorLayoutInfo, nullptr,
                                        &mTextureDescriptorSetLayout),
            "vkCreateDescriptorSetLayout");

    VkPipelineLayoutCreateInfo pipelineLayoutInfo{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO
    };
    VkPushConstantRange transformPushRange{};
    transformPushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    transformPushRange.size = sizeof(TransformPushConstants);
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &mTextureDescriptorSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &transformPushRange;
    CheckVk(vkCreatePipelineLayout(mDevice, &pipelineLayoutInfo, nullptr, &mPipelineLayout),
            "vkCreatePipelineLayout");
    CreateNativePicaShaderResources();
}

} // namespace Fast

#endif
