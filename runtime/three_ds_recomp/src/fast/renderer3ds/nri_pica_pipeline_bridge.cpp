#include "fast/renderer3ds/native_draw_state.h"
#include "fast/renderer3ds/nri_pica_pipeline_bridge.h"
#include "fast/renderer/preparation_host.h"
#include <chrono>

#ifdef ENABLE_RENDERER3DS_VULKAN

#include "fast/renderer3ds/pica_nri_shader_contract.h"
#include "fast/renderer3ds/nri_pica_pipeline_identity.h"
#include "fast/renderer3ds/pica_device_pipeline_pool.h"
#include "fast/renderer3ds/pica_nri_upload.h"
#include "fast/renderer3ds/pica_preparation_queue.h"
#include "fast/renderer3ds/pica_vrs.h"
#include "fast/renderer3ds/vulkan_pipeline_cache_store.h"

#ifdef ENABLE_RENDERER3DS_NRI
#include "nri_pica_upload_arena.h"
#include <Extensions/NRIHelper.h>
#include <NRI.h>
#if !defined(TRIAEVUM_NRI_GPL_ABI) || TRIAEVUM_NRI_GPL_ABI != 1
#error "Apply the pinned TriAevum NRI graphics pipeline library ABI patch before building"
#endif
#endif

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <vector>

namespace Fast::Renderer3ds {
namespace {

// Image/sampler pairs a PICA draw binds: the native units and the extension
// samplers (shadow atlases, contact shadows).
constexpr size_t kTextureSlotCount = 11U;

#ifdef ENABLE_RENDERER3DS_NRI
nri::Topology ToNriTopology(VkPrimitiveTopology topology) {
    switch (topology) {
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST:
            return nri::Topology::TRIANGLE_LIST;
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:
            return nri::Topology::TRIANGLE_STRIP;
        default:
            return nri::Topology::MAX_NUM;
    }
}

nri::CullMode ToNriCullMode(VkCullModeFlags mode) {
    switch (mode) {
        case VK_CULL_MODE_NONE: return nri::CullMode::NONE;
        case VK_CULL_MODE_FRONT_BIT: return nri::CullMode::FRONT;
        case VK_CULL_MODE_BACK_BIT: return nri::CullMode::BACK;
        default: return nri::CullMode::MAX_NUM;
    }
}

nri::CompareOp ToNriCompare(VkCompareOp operation) {
    switch (operation) {
        case VK_COMPARE_OP_NEVER: return nri::CompareOp::NEVER;
        case VK_COMPARE_OP_LESS: return nri::CompareOp::LESS;
        case VK_COMPARE_OP_EQUAL: return nri::CompareOp::EQUAL;
        case VK_COMPARE_OP_LESS_OR_EQUAL: return nri::CompareOp::LESS_EQUAL;
        case VK_COMPARE_OP_GREATER: return nri::CompareOp::GREATER;
        case VK_COMPARE_OP_NOT_EQUAL: return nri::CompareOp::NOT_EQUAL;
        case VK_COMPARE_OP_GREATER_OR_EQUAL:
            return nri::CompareOp::GREATER_EQUAL;
        case VK_COMPARE_OP_ALWAYS: return nri::CompareOp::ALWAYS;
        default: return nri::CompareOp::NONE;
    }
}

nri::StencilOp ToNriStencil(VkStencilOp operation) {
    switch (operation) {
        case VK_STENCIL_OP_KEEP: return nri::StencilOp::KEEP;
        case VK_STENCIL_OP_ZERO: return nri::StencilOp::ZERO;
        case VK_STENCIL_OP_REPLACE: return nri::StencilOp::REPLACE;
        case VK_STENCIL_OP_INCREMENT_AND_CLAMP:
            return nri::StencilOp::INCREMENT_AND_CLAMP;
        case VK_STENCIL_OP_DECREMENT_AND_CLAMP:
            return nri::StencilOp::DECREMENT_AND_CLAMP;
        case VK_STENCIL_OP_INVERT: return nri::StencilOp::INVERT;
        case VK_STENCIL_OP_INCREMENT_AND_WRAP:
            return nri::StencilOp::INCREMENT_AND_WRAP;
        case VK_STENCIL_OP_DECREMENT_AND_WRAP:
            return nri::StencilOp::DECREMENT_AND_WRAP;
        default: return nri::StencilOp::KEEP;
    }
}

nri::BlendFactor ToNriBlendFactor(VkBlendFactor factor) {
    switch (factor) {
        case VK_BLEND_FACTOR_ZERO: return nri::BlendFactor::ZERO;
        case VK_BLEND_FACTOR_ONE: return nri::BlendFactor::ONE;
        case VK_BLEND_FACTOR_SRC_COLOR: return nri::BlendFactor::SRC_COLOR;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR:
            return nri::BlendFactor::ONE_MINUS_SRC_COLOR;
        case VK_BLEND_FACTOR_DST_COLOR: return nri::BlendFactor::DST_COLOR;
        case VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR:
            return nri::BlendFactor::ONE_MINUS_DST_COLOR;
        case VK_BLEND_FACTOR_SRC_ALPHA: return nri::BlendFactor::SRC_ALPHA;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA:
            return nri::BlendFactor::ONE_MINUS_SRC_ALPHA;
        case VK_BLEND_FACTOR_DST_ALPHA: return nri::BlendFactor::DST_ALPHA;
        case VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA:
            return nri::BlendFactor::ONE_MINUS_DST_ALPHA;
        case VK_BLEND_FACTOR_CONSTANT_COLOR:
            return nri::BlendFactor::CONSTANT_COLOR;
        case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR:
            return nri::BlendFactor::ONE_MINUS_CONSTANT_COLOR;
        case VK_BLEND_FACTOR_CONSTANT_ALPHA:
            return nri::BlendFactor::CONSTANT_ALPHA;
        case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA:
            return nri::BlendFactor::ONE_MINUS_CONSTANT_ALPHA;
        case VK_BLEND_FACTOR_SRC_ALPHA_SATURATE:
            return nri::BlendFactor::SRC_ALPHA_SATURATE;
        case VK_BLEND_FACTOR_SRC1_COLOR:
            return nri::BlendFactor::SRC1_COLOR;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR:
            return nri::BlendFactor::ONE_MINUS_SRC1_COLOR;
        case VK_BLEND_FACTOR_SRC1_ALPHA:
            return nri::BlendFactor::SRC1_ALPHA;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA:
            return nri::BlendFactor::ONE_MINUS_SRC1_ALPHA;
        default: return nri::BlendFactor::ZERO;
    }
}

nri::BlendOp ToNriBlendOp(VkBlendOp operation) {
    switch (operation) {
        case VK_BLEND_OP_ADD: return nri::BlendOp::ADD;
        case VK_BLEND_OP_SUBTRACT: return nri::BlendOp::SUBTRACT;
        case VK_BLEND_OP_REVERSE_SUBTRACT:
            return nri::BlendOp::REVERSE_SUBTRACT;
        case VK_BLEND_OP_MIN: return nri::BlendOp::MIN;
        case VK_BLEND_OP_MAX: return nri::BlendOp::MAX;
        default: return nri::BlendOp::ADD;
    }
}

bool ReferencesBlendConstants(VkBlendFactor factor) {
    return factor == VK_BLEND_FACTOR_CONSTANT_COLOR ||
           factor == VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR ||
           factor == VK_BLEND_FACTOR_CONSTANT_ALPHA ||
           factor == VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
}

nri::LogicOp ToNriLogic(VkLogicOp operation) {
    switch (operation) {
        case VK_LOGIC_OP_CLEAR: return nri::LogicOp::CLEAR;
        case VK_LOGIC_OP_AND: return nri::LogicOp::AND;
        case VK_LOGIC_OP_AND_REVERSE: return nri::LogicOp::AND_REVERSE;
        case VK_LOGIC_OP_COPY: return nri::LogicOp::COPY;
        case VK_LOGIC_OP_AND_INVERTED: return nri::LogicOp::AND_INVERTED;
        case VK_LOGIC_OP_NO_OP: return nri::LogicOp::NONE;
        case VK_LOGIC_OP_XOR: return nri::LogicOp::XOR;
        case VK_LOGIC_OP_OR: return nri::LogicOp::OR;
        case VK_LOGIC_OP_NOR: return nri::LogicOp::NOR;
        case VK_LOGIC_OP_EQUIVALENT: return nri::LogicOp::EQUIVALENT;
        case VK_LOGIC_OP_INVERT: return nri::LogicOp::INVERT;
        case VK_LOGIC_OP_OR_REVERSE: return nri::LogicOp::OR_REVERSE;
        case VK_LOGIC_OP_COPY_INVERTED:
            return nri::LogicOp::COPY_INVERTED;
        case VK_LOGIC_OP_OR_INVERTED:
            return nri::LogicOp::OR_INVERTED;
        case VK_LOGIC_OP_NAND: return nri::LogicOp::NAND;
        case VK_LOGIC_OP_SET: return nri::LogicOp::SET;
        default: return nri::LogicOp::NONE;
    }
}

nri::StencilDesc ToNriStencilDesc(const VkStencilOpState& state) {
    nri::StencilDesc result{};
    result.compareOp = ToNriCompare(state.compareOp);
    result.failOp = ToNriStencil(state.failOp);
    result.passOp = ToNriStencil(state.passOp);
    result.depthFailOp = ToNriStencil(state.depthFailOp);
    result.writeMask = static_cast<uint8_t>(state.writeMask);
    result.compareMask = static_cast<uint8_t>(state.compareMask);
    return result;
}

nri::Filter ToNriFilter(VkFilter filter) {
    return filter == VK_FILTER_LINEAR ? nri::Filter::LINEAR
                                      : nri::Filter::NEAREST;
}

nri::AddressMode ToNriAddressMode(VkSamplerAddressMode mode) {
    switch (mode) {
        case VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:
            return nri::AddressMode::CLAMP_TO_EDGE;
        case VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:
            return nri::AddressMode::MIRRORED_REPEAT;
        default:
            return nri::AddressMode::REPEAT;
    }
}
#endif

} // namespace

struct NriPicaSamplerKey {
    VkFilter MinFilter = VK_FILTER_NEAREST;
    VkFilter MagFilter = VK_FILTER_NEAREST;
    VkSamplerMipmapMode MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    VkSamplerAddressMode AddressU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    VkSamplerAddressMode AddressV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    float MipBias = 0.0F;
    float MinLod = 0.0F;
    float MaxLod = 0.0F;
    bool Integer = false;
    uint8_t Anisotropy = 1;

    auto operator<=>(const NriPicaSamplerKey&) const = default;
};

struct NriPicaPipelineBridge::Impl {
    // Preparation threads update statistics and the lazily created cache.
    mutable std::mutex StatisticsMutex;
    std::mutex PipelineCacheMutex;
    NriPicaPipelineStatistics Statistics;
    NriPicaInterop* Interop = nullptr;
    std::string Reason = "NRI PICA pipeline bridge is not initialized";
#ifdef ENABLE_RENDERER3DS_NRI
    std::unordered_map<VkPipeline, nri::Pipeline*> Pipelines;
    std::map<NriPicaPipelineId, std::shared_ptr<nri::Pipeline>> OwnedPipelines;
    PicaDevicePipelinePool<nri::Pipeline> OwnedPipelineObjects;
    NriPicaPipelineIdentity OwnedPipelineIdentity;
    std::map<NriPicaPipelineId, bool> OwnedPipelineUsesBlendConstants;
    // A background creation owns a copy of its description; ids that asked
    // for an equal pipeline meanwhile adopt the same object.
    struct OwnedCreation {
        NriPicaGraphicsPipelineDesc Desc;
        std::vector<uint32_t> Vertex;
        std::vector<uint32_t> Fragment;
        std::vector<VkVertexInputBindingDescription> Bindings;
        std::vector<VkVertexInputAttributeDescription> Attributes;
        NriPicaPipelineFactory Factory = NriPicaPipelineFactory::Default;
        std::vector<uint8_t> Key;
        std::vector<NriPicaPipelineId> Ids;
        nri::Pipeline* Result = nullptr;
        std::shared_ptr<PicaPreparationTask> Task;
        PicaPreparationQueue* Queue = nullptr;
    };
    std::map<std::vector<uint8_t>, std::shared_ptr<OwnedCreation>> PendingCreations;
    std::map<NriPicaPipelineId, std::shared_ptr<OwnedCreation>> PendingOwned;
    std::set<NriPicaPipelineId> FailedOwned;
    nri::PipelineLayout* DescriptorLayout = nullptr;
    nri::PipelineCache* PipelineCache = nullptr;
    bool PipelineCacheAttempted = false;
    struct DescriptorPoolBlock {
        nri::DescriptorPool* Pool = nullptr;
        std::vector<nri::DescriptorSet*> Sets;
    };
    // Valid only for adjacent draws in one rendering scope. Never retain
    // pointers into draw spans or skip a draw based on state equality.
    struct DrawState {
        nri::CommandBuffer* Command = nullptr;
        nri::Pipeline* Pipeline = nullptr;
        NativeGeometryBindings Geometry;
        nri::Buffer* GeometryBuffer = nullptr;
        NativeDynamicState Dynamic;
        bool UsesBlend = false;
        VkViewport Viewport{};
        VkRect2D Scissor{};
        std::array<float, 8> Root{};
        NativeSetHistory<const nri::Descriptor*, nri::DescriptorSet*, kPicaNriDescriptorBindings.size()> Sets;
        nri::DescriptorPool* Pool = nullptr;
    } Last;
    struct {
        uint64_t Draws = 0, Native = 0, DirectMaterials = 0, ComplexMaterials = 0;
        uint64_t GeometryBindsSaved = 0, PoolBindsSaved = 0;
        uint64_t BindsSaved = 0, SetsSaved = 0, SetsRebound = 0, CrossPipelineSets = 0, ViewsSaved = 0;
        uint64_t DynamicSaved = 0, ImageLookupsSaved = 0;
        uint64_t Frame = 0;
    } Stats;
    struct FrameDescriptors {
        struct UniformView {
            nri::Buffer* Buffer = nullptr;
            uint64_t Offset = 0, Size = 0;
            nri::Descriptor* View = nullptr;
        };
        // Immutable descriptors live until this frame slot's fence. Match
        // alternating A/B/A ranges, including the backing buffer after growth.
        struct UniformHistory {
            std::array<UniformView, 4> Views{};
            size_t Next = 0;
        };
        std::array<UniformHistory, kNriPicaUniformBindingCount> Recent{};
        std::vector<DescriptorPoolBlock> Pools;
        std::vector<nri::Descriptor*> TransientViews;
        std::unique_ptr<NriPicaUploadArena> UploadArena;
        uint64_t FrameId = std::numeric_limits<uint64_t>::max();
        size_t Used = 0;
        // The seam binding of draws without seam data (one of TransientViews).
        nri::Descriptor* SeamFallback = nullptr;
        VkBuffer SeamFallbackBuffer = VK_NULL_HANDLE;
    };
    std::vector<FrameDescriptors> Frames;
    std::map<NriPicaSamplerKey, nri::Descriptor*> Samplers;
    // Last sampler per texture slot in BindOwnedDraw.
    std::array<std::pair<NriPicaSamplerKey, nri::Descriptor*>, kTextureSlotCount> RecentSamplers{};
    bool OwnedDraws = false;
    bool PreferOwnedUploads = false;
    bool RebindSets = true;
    bool ReuseSetsAcrossPipelines = false;
    bool PipelineLibrariesEnabled = false;
    bool PipelineLibrariesAvailable = false;
    bool PreferFastPipelineCompilation = false;
    bool LastDrawUploadsOwned = false;
    uint64_t LastDrawUploadBytes = 0;
    uint32_t DescriptorSetsPerPool = 0;

    bool AddDescriptorPool(FrameDescriptors& frame, nri::CoreInterface& core,
                           nri::Device& device) {
        frame.Pools.emplace_back();
        auto& block = frame.Pools.back();
        block.Sets.resize(DescriptorSetsPerPool);
        nri::DescriptorPoolDesc pool{};
        pool.descriptorSetMaxNum = DescriptorSetsPerPool;
        pool.constantBufferMaxNum =
            static_cast<uint32_t>(std::tuple_size_v<decltype(NriPicaOwnedDrawDesc::Uniforms)>) *
            DescriptorSetsPerPool;
        pool.textureMaxNum = static_cast<uint32_t>(kTextureSlotCount) * DescriptorSetsPerPool;
        pool.storageTextureMaxNum = DescriptorSetsPerPool;
        pool.samplerMaxNum = static_cast<uint32_t>(kTextureSlotCount) * DescriptorSetsPerPool;
        pool.structuredBufferMaxNum = DescriptorSetsPerPool;
        if (core.CreateDescriptorPool(device, pool, block.Pool) != nri::Result::SUCCESS ||
            core.AllocateDescriptorSets(*block.Pool, *DescriptorLayout, 0,
                block.Sets.data(), DescriptorSetsPerPool, 0) != nri::Result::SUCCESS) {
            if (block.Pool != nullptr) core.DestroyDescriptorPool(block.Pool);
            frame.Pools.pop_back();
            return false;
        }
        return true;
    }
#endif
};

NriPicaPipelineBridge::NriPicaPipelineBridge()
    : mImpl(std::make_unique<Impl>()) {}
NriPicaPipelineBridge::~NriPicaPipelineBridge() { Shutdown(); }

bool NriPicaPipelineBridge::Initialize(
    NriPicaInterop& interop,
    const NriPicaExecutionConfig& config) {
    Shutdown();
    if (!interop.Available()) {
        mImpl->Reason = interop.UnavailableReason();
        return false;
    }
#ifndef ENABLE_RENDERER3DS_NRI
    mImpl->Reason = "NRI PICA pipeline bridge was not compiled";
    return false;
#else
    if (config.FrameSlotCount == 0U ||
        config.DescriptorSetsPerPool == 0U ||
        config.DescriptorSetsPerPool > std::numeric_limits<uint32_t>::max() / kTextureSlotCount) {
        mImpl->Reason = "NRI PICA execution configuration is invalid";
        return false;
    }
    mImpl->Interop = &interop;
    mImpl->Frames.resize(config.FrameSlotCount);
    std::array<nri::DescriptorRangeDesc,
               kPicaNriDescriptorBindings.size()> ranges{};
    const auto descriptorType = [](PicaNriDescriptorKind kind) {
        switch (kind) {
            case PicaNriDescriptorKind::ConstantBuffer:
                return nri::DescriptorType::CONSTANT_BUFFER;
            case PicaNriDescriptorKind::Texture:
                return nri::DescriptorType::TEXTURE;
            case PicaNriDescriptorKind::StorageTexture:
                return nri::DescriptorType::STORAGE_TEXTURE;
            case PicaNriDescriptorKind::Sampler:
                return nri::DescriptorType::SAMPLER;
            case PicaNriDescriptorKind::StructuredBuffer:
                return nri::DescriptorType::STRUCTURED_BUFFER;
        }
        return nri::DescriptorType::MUTABLE;
    };
    for (size_t index = 0; index < ranges.size(); ++index) {
        const auto& binding = kPicaNriDescriptorBindings[index];
        ranges[index] = {
            binding.Binding, 1U, descriptorType(binding.Kind),
            binding.Stage == PicaNriShaderStage::Vertex
                ? nri::StageBits::VERTEX_SHADER
                : nri::StageBits::FRAGMENT_SHADER};
    }
    nri::DescriptorSetDesc descriptorSet{};
    descriptorSet.registerSpace = 0;
    descriptorSet.ranges = ranges.data();
    descriptorSet.rangeNum = static_cast<uint32_t>(ranges.size());
    nri::RootConstantDesc rootConstants{};
    rootConstants.registerIndex = 0;
    rootConstants.size = 8U * sizeof(float);
    rootConstants.shaderStages =
        nri::StageBits::VERTEX_SHADER |
        nri::StageBits::FRAGMENT_SHADER;
    nri::PipelineLayoutDesc layout{};
    layout.rootRegisterSpace = 1;
    layout.rootConstants = &rootConstants;
    layout.rootConstantNum = 1;
    layout.descriptorSets = &descriptorSet;
    layout.descriptorSetNum = 1;
    layout.shaderStages =
        nri::StageBits::VERTEX_SHADER |
        nri::StageBits::FRAGMENT_SHADER;
    layout.flags =
        nri::PipelineLayoutBits::IGNORE_GLOBAL_SPIRV_OFFSETS;
    nri::CoreInterface* core = interop.Core();
    nri::Device* device = interop.Device();
    if (!ValidatePicaNriDescriptorContract() || core == nullptr ||
        device == nullptr ||
        core->CreatePipelineLayout(
            *device, layout, mImpl->DescriptorLayout) !=
            nri::Result::SUCCESS) {
        mImpl->Reason =
            "NRI PICA descriptor pipeline layout creation failed";
        mImpl->Interop = nullptr;
        return false;
    }
    mImpl->OwnedDraws = config.OwnedDraws;
    mImpl->PreferOwnedUploads = config.PreferOwnedUploads;
    const char* rebind = std::getenv("TRIAEVUM_NRI_SET_REBIND");
    mImpl->RebindSets = !rebind || std::string_view(rebind) != "0";
    mImpl->ReuseSetsAcrossPipelines = config.ReuseSetsAcrossPipelines;
    mImpl->PipelineLibrariesEnabled = config.PipelineLibrariesEnabled;
    mImpl->PipelineLibrariesAvailable =
        config.PipelineLibrariesEnabled || config.PipelineLibrariesAvailable;
    mImpl->PreferFastPipelineCompilation = config.PreferFastPipelineCompilation;
    mImpl->DescriptorSetsPerPool = config.DescriptorSetsPerPool;
    if (mImpl->OwnedDraws) {
        for (auto& frame : mImpl->Frames) {
            if (!mImpl->AddDescriptorPool(frame, *core, *device)) {
                mImpl->OwnedDraws = false;
                break;
            }
        }
        if (!mImpl->OwnedDraws) {
            for (auto& frame : mImpl->Frames) {
                for (const auto& block : frame.Pools)
                    core->DestroyDescriptorPool(block.Pool);
                frame = {};
            }
        }
    }
    mImpl->Reason.clear();
    return true;
#endif
}

bool NriPicaPipelineBridge::InitializePipelineCache(std::span<const uint8_t> data) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)data;
    return false;
#else
    if (!Available()) return false;
    std::lock_guard lock(mImpl->PipelineCacheMutex);
    if (mImpl->PipelineCacheAttempted) return mImpl->PipelineCache != nullptr;
    mImpl->PipelineCacheAttempted = true;
    nri::PipelineCacheDesc desc{};
    desc.data = data.data();
    desc.size = data.size();
    auto* core = mImpl->Interop->Core();
    auto result = core->CreatePipelineCache(*mImpl->Interop->Device(), desc, mImpl->PipelineCache);
    if (result == nri::Result::SUCCESS && mImpl->PipelineCache != nullptr) {
        std::lock_guard statistics(mImpl->StatisticsMutex);
        mImpl->Statistics.InitialCacheBytes = data.size();
    }
    if (result != nri::Result::SUCCESS && !data.empty()) {
        mImpl->PipelineCache = nullptr;
        desc = {};
        result = core->CreatePipelineCache(*mImpl->Interop->Device(), desc, mImpl->PipelineCache);
    }
    if (result != nri::Result::SUCCESS) mImpl->PipelineCache = nullptr;
    return mImpl->PipelineCache != nullptr;
#endif
}

std::vector<uint8_t> NriPicaPipelineBridge::GetPipelineCacheData(uint64_t maximumBytes) const {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)maximumBytes;
    return {};
#else
    if (!Available() || mImpl->PipelineCache == nullptr) return {};
    auto* core = mImpl->Interop->Core();
    uint64_t size = 0;
    const uint64_t limit = maximumBytes == 0
        ? kMaximumNriPipelineCacheBytes
        : std::min(maximumBytes, kMaximumNriPipelineCacheBytes);
    if (core->GetPipelineCacheData(*mImpl->PipelineCache, nullptr, size) != nri::Result::SUCCESS ||
        size == 0) return {};
    if (size > limit) {
        std::fprintf(stderr, "TRIAEVUM_NRI_PIPELINE_CACHE_%s result=deferred bytes=%llu limit=%llu\n",
                     limit < kMaximumNriPipelineCacheBytes ? "FLUSH" : "SNAPSHOT",
                     static_cast<unsigned long long>(size), static_cast<unsigned long long>(limit));
        return {};
    }
#if defined(__ANDROID__)
    // Reading the snapshot allocates a copy while the driver still owns its cache.
    // Keep the memory reserve even when refreshing a large, already warmed cache.
    constexpr uint64_t largeSnapshot = 128ULL * 1024ULL * 1024ULL;
    if (size > largeSnapshot) {
        const auto memory = Renderer::QueryHostMemory();
        if (!memory.Known ||
            memory.AvailableBytes < Renderer::PreparationMemoryReserveBytes(memory.TotalBytes) + 2U * size) {
            std::fprintf(stderr, "TRIAEVUM_NRI_PIPELINE_CACHE_SNAPSHOT result=deferred_memory bytes=%llu\n",
                         static_cast<unsigned long long>(size));
            return {};
        }
    }
#endif
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (core->GetPipelineCacheData(*mImpl->PipelineCache, data.data(), size) != nri::Result::SUCCESS ||
        size == 0 || size > data.size()) return {};
    data.resize(static_cast<size_t>(size));
    return data;
#endif
}

uint64_t NriPicaTraceProgramHash(std::span<const uint32_t> words) noexcept {
    uint64_t hash = 1469598103934665603ULL;
    for (const uint32_t word : words)
        for (int shift = 0; shift < 32; shift += 8) {
            hash ^= (word >> shift) & 0xffU;
            hash *= 1099511628211ULL;
        }
    return hash;
}

bool NriPicaPipelineTraceEnabled() noexcept {
    static const bool enabled = [] {
        const char* value = std::getenv("TRIAEVUM_NRI_PIPELINE_TRACE");
        return value != nullptr && value[0] == '1';
    }();
    return enabled;
}

#ifdef ENABLE_RENDERER3DS_NRI
namespace {
// TRIAEVUM_NRI_PIPELINE_TRACE=1: one line per created pipeline with the full
// creation input (programs by content hash), so a prepared cache can be
// compared field by field with what a game session creates.
void TracePipelineCreation(const NriPicaGraphicsPipelineDesc& desc, bool libraries, long long nanoseconds) {
    if (!NriPicaPipelineTraceEnabled())
        return;
    std::string line = "TRIAEVUM_NRI_PIPELINE_CREATE";
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), " vs=%016llx fs=%016llx libraries=%u ms=%.3f",
                  static_cast<unsigned long long>(NriPicaTraceProgramHash(desc.VertexSpirv)),
                  static_cast<unsigned long long>(NriPicaTraceProgramHash(desc.FragmentSpirv)), libraries ? 1U : 0U,
                  static_cast<double>(nanoseconds) / 1.0e6);
    line += buffer;
    std::snprintf(buffer, sizeof(buffer),
                  " topo=%u cull=%u front=%u samples=%u a2c=%u depth=%u/%u/%u stencil=%u logic=%u/%u ds=%u colors=%u",
                  unsigned(desc.Topology), unsigned(desc.CullMode), unsigned(desc.FrontFace), unsigned(desc.Samples),
                  unsigned(desc.AlphaToCoverage), unsigned(desc.DepthTest), unsigned(desc.DepthWrite),
                  unsigned(desc.DepthCompare), unsigned(desc.StencilTest), unsigned(desc.LogicOpEnabled),
                  unsigned(desc.LogicOp), unsigned(desc.DepthStencilFormat), desc.ColorAttachmentCount);
    line += buffer;
    if (desc.StencilTest) {
        for (const auto* face : { &desc.FrontStencil, &desc.BackStencil }) {
            std::snprintf(buffer, sizeof(buffer), " st=%u/%u/%u/%u/%x/%x", unsigned(face->failOp),
                          unsigned(face->passOp), unsigned(face->depthFailOp), unsigned(face->compareOp),
                          face->compareMask, face->writeMask);
            line += buffer;
        }
    }
    for (uint32_t index = 0; index < desc.ColorAttachmentCount && index < desc.Colors.size(); ++index) {
        const auto& color = desc.Colors[index];
        std::snprintf(buffer, sizeof(buffer), " c%u=%u:%u:%u/%u/%u/%u/%u/%u:%x", index,
                      unsigned(desc.ColorFormats[index]), unsigned(color.blendEnable),
                      unsigned(color.srcColorBlendFactor), unsigned(color.dstColorBlendFactor),
                      unsigned(color.colorBlendOp), unsigned(color.srcAlphaBlendFactor),
                      unsigned(color.dstAlphaBlendFactor), unsigned(color.alphaBlendOp), color.colorWriteMask);
        line += buffer;
    }
    for (const auto& binding : desc.VertexBindings) {
        std::snprintf(buffer, sizeof(buffer), " b%u=%u/%u", binding.binding, binding.stride,
                      unsigned(binding.inputRate));
        line += buffer;
    }
    for (const auto& attribute : desc.VertexAttributes) {
        std::snprintf(buffer, sizeof(buffer), " a%u=%u/%u/%u", attribute.location, attribute.binding,
                      unsigned(attribute.format), attribute.offset);
        line += buffer;
    }
    line += '\n';
    std::fputs(line.c_str(), stderr);
}
} // namespace

nri::PipelineCache* NriPicaPipelineBridge::PipelineCache() const {
    std::lock_guard lock(mImpl->PipelineCacheMutex);
    return mImpl->PipelineCache;
}

nri::Pipeline* NriPicaPipelineBridge::CreatePipeline(const NriPicaGraphicsPipelineDesc& desc,
                                                     NriPicaPipelineFactory factory) {
    if (!Available() || desc.VertexSpirv.empty() || desc.FragmentSpirv.empty() ||
        desc.ColorAttachmentCount == 0U || desc.ColorAttachmentCount > kPicaColorAttachmentCount ||
        desc.VertexBindings.size() > std::numeric_limits<uint8_t>::max() ||
        desc.VertexAttributes.size() > std::numeric_limits<uint8_t>::max())
        return nullptr;
    const nri::Topology topology = ToNriTopology(desc.Topology);
    const nri::CullMode cullMode = ToNriCullMode(desc.CullMode);
    if (topology == nri::Topology::MAX_NUM ||
        cullMode == nri::CullMode::MAX_NUM)
        return nullptr;

    std::vector<nri::VertexStreamDesc> streams;
    streams.reserve(desc.VertexBindings.size());
    for (const auto& binding : desc.VertexBindings) {
        if (binding.binding >
                std::numeric_limits<uint16_t>::max() ||
            binding.stride >
                std::numeric_limits<uint16_t>::max())
            return nullptr;
        streams.push_back({
            static_cast<uint16_t>(binding.binding),
            binding.inputRate == VK_VERTEX_INPUT_RATE_INSTANCE
                ? nri::VertexStreamStepRate::PER_INSTANCE
                : nri::VertexStreamStepRate::PER_VERTEX,
            static_cast<uint16_t>(binding.stride)});
    }
    std::vector<nri::VertexAttributeDesc> attributes;
    attributes.reserve(desc.VertexAttributes.size());
    for (const auto& attribute : desc.VertexAttributes) {
        if (attribute.binding >
                std::numeric_limits<uint16_t>::max())
            return nullptr;
        nri::VertexAttributeDesc converted{};
        converted.vk.location = attribute.location;
        converted.offset = attribute.offset;
        converted.format =
            nri::nriConvertVKFormatToNRI(attribute.format);
        converted.streamIndex =
            static_cast<uint16_t>(attribute.binding);
        if (converted.format == nri::Format::UNKNOWN)
            return nullptr;
        attributes.push_back(converted);
    }
    const nri::VertexInputDesc vertexInput{
        attributes.data(),
        static_cast<uint8_t>(attributes.size()),
        streams.data(),
        static_cast<uint8_t>(streams.size())};

    const std::array<nri::ShaderDesc, 2> shaders{{
        {nri::StageBits::VERTEX_SHADER, desc.VertexSpirv.data(),
         desc.VertexSpirv.size_bytes()},
        {nri::StageBits::FRAGMENT_SHADER, desc.FragmentSpirv.data(),
         desc.FragmentSpirv.size_bytes()},
    }};
    std::array<nri::ColorAttachmentDesc,
               kPicaColorAttachmentCount> colors{};
    for (size_t index = 0; index < desc.ColorAttachmentCount; ++index) {
        const auto& source = desc.Colors[index];
        auto& destination = colors[index];
        destination.format =
            nri::nriConvertVKFormatToNRI(desc.ColorFormats[index]);
        // An unbound guide (VK_FORMAT_UNDEFINED) declares no format; the
        // scene colour always has one.
        if (destination.format == nri::Format::UNKNOWN &&
            (index == 0U || desc.ColorFormats[index] != VK_FORMAT_UNDEFINED))
            return nullptr;
        destination.colorBlend = {
            ToNriBlendFactor(source.srcColorBlendFactor),
            ToNriBlendFactor(source.dstColorBlendFactor),
            ToNriBlendOp(source.colorBlendOp)};
        destination.alphaBlend = {
            ToNriBlendFactor(source.srcAlphaBlendFactor),
            ToNriBlendFactor(source.dstAlphaBlendFactor),
            ToNriBlendOp(source.alphaBlendOp)};
        destination.colorWriteMask =
            static_cast<nri::ColorWriteBits>(
                static_cast<uint8_t>(source.colorWriteMask));
        destination.blendEnabled = source.blendEnable != VK_FALSE;
    }
    const nri::Format depthFormat =
        nri::nriConvertVKFormatToNRI(desc.DepthStencilFormat);
    if (depthFormat == nri::Format::UNKNOWN)
        return nullptr;

    nri::MultisampleDesc multisample{};
    multisample.sampleMask = 0xFFFFFFFFU;
    multisample.sampleNum =
        static_cast<nri::Sample_t>(desc.Samples);
    multisample.alphaToCoverage = desc.AlphaToCoverage;
    nri::GraphicsPipelineDesc pipeline{};
    pipeline.pipelineLayout = mImpl->DescriptorLayout;
    pipeline.vertexInput = &vertexInput;
    pipeline.inputAssembly.topology = topology;
    pipeline.rasterization.fillMode = nri::FillMode::SOLID;
    pipeline.rasterization.cullMode = cullMode;
    pipeline.rasterization.frontCounterClockwise =
        desc.FrontFace == VK_FRONT_FACE_COUNTER_CLOCKWISE;
    pipeline.multisample = &multisample;
    // VRS phase A (pica_vrs.h): the rate is dynamic state of every PICA
    // pipeline while the switch is on; default off leaves the pipeline as is.
    pipeline.rasterization.shadingRate = PicaVrs::Dynamic();
    pipeline.outputMerger.colors = colors.data();
    pipeline.outputMerger.colorNum = desc.ColorAttachmentCount;
    pipeline.outputMerger.depth.compareOp =
        desc.DepthTest ? ToNriCompare(desc.DepthCompare)
                       : (desc.DepthWrite ? nri::CompareOp::ALWAYS
                                          : nri::CompareOp::NONE);
    pipeline.outputMerger.depth.write = desc.DepthWrite;
    if (desc.StencilTest) {
        pipeline.outputMerger.stencil.front =
            ToNriStencilDesc(desc.FrontStencil);
        pipeline.outputMerger.stencil.back =
            ToNriStencilDesc(desc.BackStencil);
    }
    pipeline.outputMerger.depthStencilFormat = depthFormat;
    pipeline.outputMerger.logicOp =
        desc.LogicOpEnabled ? ToNriLogic(desc.LogicOp)
                            : nri::LogicOp::NONE;
    if (desc.LogicOpEnabled && desc.LogicOp == VK_LOGIC_OP_NO_OP) {
        pipeline.outputMerger.logicOp = nri::LogicOp::NONE;
        for (auto& color : colors)
            color.colorWriteMask = nri::ColorWriteBits::NONE;
    }
    // Devices without the logicOp feature (MoltenVK) must not enable one.
    // COPY is the identity operation, so it is exactly "no logic op" there.
    if (pipeline.outputMerger.logicOp == nri::LogicOp::COPY &&
        !mImpl->Interop->Core()->GetDeviceDesc(*mImpl->Interop->Device()).features.logicOp)
        pipeline.outputMerger.logicOp = nri::LogicOp::NONE;
    pipeline.shaders = shaders.data();
    pipeline.shaderNum = static_cast<uint32_t>(shaders.size());
    const bool libraries = factory == NriPicaPipelineFactory::Libraries
        ? mImpl->PipelineLibrariesAvailable
        : factory == NriPicaPipelineFactory::Default && mImpl->PipelineLibrariesEnabled;
    const bool fastCompile = !libraries && mImpl->PreferFastPipelineCompilation;
    if (libraries)
        pipeline.flags = nri::GraphicsPipelineBits::USE_GRAPHICS_PIPELINE_LIBRARY;
    else if (fastCompile)
        pipeline.flags = nri::GraphicsPipelineBits::DISABLE_OPTIMIZATION;
    // Reuse driver compilation across layout/raster variants and Reset().
    // Cache failure is non-fatal: the same canonical pipeline remains valid.
    InitializePipelineCache();
    pipeline.cache = mImpl->PipelineCache;
    nri::Pipeline* owned = nullptr;
    const auto start = std::chrono::steady_clock::now();
    auto result = mImpl->Interop->Core()->CreateGraphicsPipeline(
        *mImpl->Interop->Device(), pipeline, owned);
    bool fallback = false;
    const bool retryFastCompile = fastCompile &&
        (result == nri::Result::FAILURE || result == nri::Result::UNSUPPORTED ||
         result == nri::Result::INVALID_ARGUMENT);
    if ((result != nri::Result::SUCCESS || owned == nullptr) && (libraries || retryFastCompile)) {
        // Retry rejected optional pipeline modes with the standard factory.
        pipeline.flags = nri::GraphicsPipelineBits::NONE;
        owned = nullptr;
        result = mImpl->Interop->Core()->CreateGraphicsPipeline(
            *mImpl->Interop->Device(), pipeline, owned);
        fallback = true;
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - start).count();
    TracePipelineCreation(desc, libraries && !fallback, elapsed);
#if defined(__ANDROID__)
    if (elapsed >= 50'000'000) {
        std::fprintf(stderr, "TRIAEVUM_PICA_PIPELINE_SLOW ms=%.1f fast_compile=%u fallback=%u fs=%016llx\n",
                     static_cast<double>(elapsed) / 1.0e6, unsigned(fastCompile), unsigned(fallback),
                     static_cast<unsigned long long>(NriPicaTraceProgramHash(desc.FragmentSpirv)));
    }
#endif
    const bool created = result == nri::Result::SUCCESS && owned != nullptr;
    std::lock_guard statistics(mImpl->StatisticsMutex);
    ++mImpl->Statistics.CreationAttempts;
    mImpl->Statistics.CreationNanoseconds += elapsed;
    mImpl->Statistics.LibraryFallbacks += libraries && fallback && created ? 1U : 0U;
    if (fallback || !created) {
        // Always reported, for the first few: which program the driver refused.
        if (const auto reported = ++mImpl->Statistics.CreationFailures; reported <= 16U)
            std::fprintf(stderr,
                         "TRIAEVUM_NRI_PIPELINE_CREATE_FAILED vs=%016llx fs=%016llx libraries=%u result=%d "
                         "fallback=%s\n",
                         static_cast<unsigned long long>(NriPicaTraceProgramHash(desc.VertexSpirv)),
                         static_cast<unsigned long long>(NriPicaTraceProgramHash(desc.FragmentSpirv)),
                         libraries ? 1U : 0U, static_cast<int>(result),
                         !fallback ? "none" : created ? "monolithic" : "failed");
    }
    if (!created)
        return nullptr;
    ++mImpl->Statistics.Created;
    return owned;
}
#endif

bool NriPicaPipelineBridge::PreparePipeline(const NriPicaGraphicsPipelineDesc& desc,
                                            NriPicaPipelineFactory factory) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)desc;
    (void)factory;
    return false;
#else
    auto* pipeline = CreatePipeline(desc, factory);
    if (!pipeline) return false;
    mImpl->Interop->Core()->DestroyPipeline(pipeline);
    return true;
#endif
}

NriPicaPipelineStatistics NriPicaPipelineBridge::PipelineStatistics() const {
    std::lock_guard statistics(mImpl->StatisticsMutex);
    return mImpl->Statistics;
}

#ifdef ENABLE_RENDERER3DS_NRI
namespace {
bool UsesBlendConstants(const NriPicaGraphicsPipelineDesc& desc) {
    return std::any_of(desc.Colors.begin(), desc.Colors.end(),
        [](const VkPipelineColorBlendAttachmentState& color) {
            return ReferencesBlendConstants(color.srcColorBlendFactor) ||
                   ReferencesBlendConstants(color.dstColorBlendFactor) ||
                   ReferencesBlendConstants(color.srcAlphaBlendFactor) ||
                   ReferencesBlendConstants(color.dstAlphaBlendFactor);
        });
}

bool ValidOwnedDesc(const NriPicaGraphicsPipelineDesc& desc) {
    return !desc.VertexSpirv.empty() && !desc.FragmentSpirv.empty() &&
           desc.ColorAttachmentCount != 0 && desc.ColorAttachmentCount <= kPicaColorAttachmentCount;
}
} // namespace

void NriPicaPipelineBridge::AdoptOwnedPipeline(
    NriPicaPipelineId pipelineId, std::shared_ptr<nri::Pipeline> owned,
    const NriPicaGraphicsPipelineDesc& desc) {
    mImpl->OwnedPipelines.emplace(pipelineId, std::move(owned));
    mImpl->OwnedPipelineUsesBlendConstants.emplace(pipelineId, UsesBlendConstants(desc));
}
#endif

NriPicaPipelineRequest NriPicaPipelineBridge::RequestOwnedPipeline(
    NriPicaPipelineId pipelineId, const NriPicaGraphicsPipelineDesc& desc,
    NriPicaPipelineFactory factory, PicaPreparationQueue& queue) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)pipelineId;
    (void)desc;
    (void)factory;
    (void)queue;
    return NriPicaPipelineRequest::Failed;
#else
    if (mImpl->OwnedPipelines.contains(pipelineId)) return NriPicaPipelineRequest::Ready;
    if (mImpl->FailedOwned.contains(pipelineId)) return NriPicaPipelineRequest::Failed;
    if (mImpl->PendingOwned.contains(pipelineId)) return PollOwnedPipeline(pipelineId);
    if (!pipelineId || !Available() || !ValidOwnedDesc(desc)) {
        mImpl->FailedOwned.insert(pipelineId);
        return NriPicaPipelineRequest::Failed;
    }
    auto key = mImpl->OwnedPipelineIdentity.Build(desc);
    if (auto owned = mImpl->OwnedPipelineObjects.Find(key)) {
        std::lock_guard statistics(mImpl->StatisticsMutex);
        ++mImpl->Statistics.OwnedReuses;
        AdoptOwnedPipeline(pipelineId, std::move(owned), desc);
        return NriPicaPipelineRequest::Ready;
    }
    if (const auto pending = mImpl->PendingCreations.find(key); pending != mImpl->PendingCreations.end()) {
        pending->second->Ids.push_back(pipelineId);
        mImpl->PendingOwned.emplace(pipelineId, pending->second);
        return PollOwnedPipeline(pipelineId);
    }
    auto creation = std::make_shared<Impl::OwnedCreation>();
    creation->Desc = desc;
    creation->Vertex.assign(desc.VertexSpirv.begin(), desc.VertexSpirv.end());
    creation->Fragment.assign(desc.FragmentSpirv.begin(), desc.FragmentSpirv.end());
    creation->Bindings.assign(desc.VertexBindings.begin(), desc.VertexBindings.end());
    creation->Attributes.assign(desc.VertexAttributes.begin(), desc.VertexAttributes.end());
    creation->Desc.VertexSpirv = creation->Vertex;
    creation->Desc.FragmentSpirv = creation->Fragment;
    creation->Desc.VertexBindings = creation->Bindings;
    creation->Desc.VertexAttributes = creation->Attributes;
    creation->Factory = factory;
    creation->Key = key;
    creation->Ids.push_back(pipelineId);
    creation->Queue = &queue;
    {
        std::lock_guard statistics(mImpl->StatisticsMutex);
        ++mImpl->Statistics.BackgroundRequests;
    }
    // Reset() completes every pending creation before the bridge state goes.
    creation->Task = queue.Submit([this, raw = creation.get()] {
        raw->Result = CreatePipeline(raw->Desc, raw->Factory);
    });
    mImpl->PendingCreations.emplace(std::move(key), creation);
    mImpl->PendingOwned.emplace(pipelineId, std::move(creation));
    return PollOwnedPipeline(pipelineId);
#endif
}

NriPicaPipelineRequest NriPicaPipelineBridge::PollOwnedPipeline(NriPicaPipelineId pipelineId) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)pipelineId;
    return NriPicaPipelineRequest::Failed;
#else
    if (mImpl->OwnedPipelines.contains(pipelineId)) return NriPicaPipelineRequest::Ready;
    const auto pending = mImpl->PendingOwned.find(pipelineId);
    if (pending == mImpl->PendingOwned.end()) return NriPicaPipelineRequest::Failed;
    const auto creation = pending->second;
    if (!creation->Task->Done()) return NriPicaPipelineRequest::Pending;
    mImpl->PendingCreations.erase(creation->Key);
    if (creation->Result == nullptr) {
        for (const auto id : creation->Ids) {
            mImpl->PendingOwned.erase(id);
            mImpl->FailedOwned.insert(id);
        }
        return NriPicaPipelineRequest::Failed;
    }
    std::shared_ptr<nri::Pipeline> owned(creation->Result,
        [core = mImpl->Interop->Core()](nri::Pipeline* value) { core->DestroyPipeline(value); });
    creation->Result = nullptr;
    {
        std::lock_guard statistics(mImpl->StatisticsMutex);
        ++mImpl->Statistics.BackgroundCreated;
    }
    for (const auto id : creation->Ids) {
        mImpl->PendingOwned.erase(id);
        AdoptOwnedPipeline(id, owned, creation->Desc);
    }
    mImpl->OwnedPipelineObjects.Retain(creation->Key, std::move(owned));
    return mImpl->OwnedPipelines.contains(pipelineId) ? NriPicaPipelineRequest::Ready
                                                      : NriPicaPipelineRequest::Failed;
#endif
}

NriPicaPipelineRequest NriPicaPipelineBridge::CompleteOwnedPipeline(NriPicaPipelineId pipelineId) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)pipelineId;
    return NriPicaPipelineRequest::Failed;
#else
    const auto pending = mImpl->PendingOwned.find(pipelineId);
    if (pending != mImpl->PendingOwned.end() && !pending->second->Task->Done()) {
        {
            std::lock_guard statistics(mImpl->StatisticsMutex);
            ++mImpl->Statistics.BackgroundCompletions;
        }
        const auto creation = pending->second;
        creation->Queue->Complete(*creation->Task);
    }
    return PollOwnedPipeline(pipelineId);
#endif
}

size_t NriPicaPipelineBridge::PendingOwnedPipelineCount() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->PendingCreations.size();
#else
    return 0U;
#endif
}

#ifdef ENABLE_RENDERER3DS_NRI
void NriPicaPipelineBridge::CompleteAllPendingPipelines() {
    for (const auto& [key, creation] : mImpl->PendingCreations) {
        creation->Queue->Complete(*creation->Task);
        if (creation->Result != nullptr && mImpl->Interop != nullptr)
            mImpl->Interop->Core()->DestroyPipeline(creation->Result);
        creation->Result = nullptr;
    }
    mImpl->PendingCreations.clear();
    mImpl->PendingOwned.clear();
    mImpl->FailedOwned.clear();
}
#endif

bool NriPicaPipelineBridge::CreateOwnedPipeline(
    NriPicaPipelineId pipelineId, const NriPicaGraphicsPipelineDesc& desc,
    NriPicaPipelineFactory factory) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)pipelineId;
    (void)desc;
    (void)factory;
    return false;
#else
    if (mImpl->PendingOwned.contains(pipelineId))
        return CompleteOwnedPipeline(pipelineId) == NriPicaPipelineRequest::Ready;
    if (!pipelineId || mImpl->OwnedPipelines.contains(pipelineId) || !Available() ||
        !ValidOwnedDesc(desc))
        return false;
    auto key = mImpl->OwnedPipelineIdentity.Build(desc);
    // A blocking first use can arrive while a different owner is preparing
    // this exact pipeline. Join it instead of compiling the same state twice.
    if (const auto pending = mImpl->PendingCreations.find(key);
        pending != mImpl->PendingCreations.end() && pending->second->Factory == factory) {
        pending->second->Ids.push_back(pipelineId);
        mImpl->PendingOwned.emplace(pipelineId, pending->second);
        return CompleteOwnedPipeline(pipelineId) == NriPicaPipelineRequest::Ready;
    }
    auto owned = mImpl->OwnedPipelineObjects.Find(key);
    if (owned) {
        std::lock_guard statistics(mImpl->StatisticsMutex);
        ++mImpl->Statistics.OwnedReuses;
    } else {
        auto* pipeline = CreatePipeline(desc, factory);
        if (!pipeline) {
            return false;
        }
        owned = std::shared_ptr<nri::Pipeline>(pipeline,
            [core = mImpl->Interop->Core()](nri::Pipeline* value) {
                core->DestroyPipeline(value);
            });
        mImpl->OwnedPipelineObjects.Retain(std::move(key), owned);
    }
    AdoptOwnedPipeline(pipelineId, std::move(owned), desc);
    return true;
#endif
}

void NriPicaPipelineBridge::InvalidateDrawState() {
#ifdef ENABLE_RENDERER3DS_NRI
    mImpl->Last.Command = nullptr;
#endif
}

bool NriPicaPipelineBridge::BindOwnedDraw(
    const NriPicaOwnedDrawDesc& desc) {
#ifndef ENABLE_RENDERER3DS_NRI
    (void)desc;
    return false;
#else
    mImpl->LastDrawUploadsOwned = false;
    mImpl->LastDrawUploadBytes = 0;
    if (!Available() || !mImpl->OwnedDraws ||
        !desc.PipelineId ||
        desc.UniformBuffer == VK_NULL_HANDLE ||
        desc.UniformBufferSize == 0U ||
        desc.VertexBuffer == VK_NULL_HANDLE ||
        desc.VertexBufferSize == 0U ||
        desc.VertexBindings.empty() ||
        desc.VertexOrIndexCount == 0U ||
        desc.StorageImage == VK_NULL_HANDLE ||
        desc.StorageFormat == VK_FORMAT_UNDEFINED ||
        desc.StorageWidth == 0U || desc.StorageHeight == 0U)
        return false;
    const auto pipeline =
        mImpl->OwnedPipelines.find(desc.PipelineId);
    nri::CommandBuffer* command =
        mImpl->Interop->CommandBuffer(desc.FrameIndex);
    auto& frame = mImpl->Frames[
        desc.FrameIndex % mImpl->Frames.size()];
    nri::CoreInterface* core = mImpl->Interop->Core();
    nri::Device* device = mImpl->Interop->Device();
    if (pipeline == mImpl->OwnedPipelines.end() ||
        command == nullptr || core == nullptr || device == nullptr ||
        frame.Pools.empty())
        return false;
    if (frame.FrameId != desc.FrameId) {
        for (nri::Descriptor* view : frame.TransientViews)
            core->DestroyDescriptor(view);
        frame.TransientViews.clear();
        frame.Recent = {};
        InvalidateDrawState();
        frame.SeamFallback = nullptr;
        frame.SeamFallbackBuffer = VK_NULL_HANDLE;
        frame.FrameId = desc.FrameId;
        frame.Used = 0;
    }
    auto& stats = mImpl->Stats;
    if (desc.FrameId >= stats.Frame + 240) {
        std::fprintf(
            stderr,
            "TRIAEVUM_HNR frame=%llu draws=%llu native_geometry=%llu pipeline_binds_saved=%llu "
            "descriptor_sets_saved=%llu descriptor_sets_rebound=%llu uniform_views_saved=%llu direct_materials=%llu "
            "complex_materials=%llu descriptor_sets_cross_pipeline=%llu "
            "dynamic_commands_saved=%llu image_lookups_saved=%llu geometry_binds_saved=%llu pool_binds_saved=%llu\n",
            static_cast<unsigned long long>(desc.FrameId), static_cast<unsigned long long>(stats.Draws),
            static_cast<unsigned long long>(stats.Native), static_cast<unsigned long long>(stats.BindsSaved),
            static_cast<unsigned long long>(stats.SetsSaved), static_cast<unsigned long long>(stats.SetsRebound),
            static_cast<unsigned long long>(stats.ViewsSaved), static_cast<unsigned long long>(stats.DirectMaterials),
            static_cast<unsigned long long>(stats.ComplexMaterials),
            static_cast<unsigned long long>(stats.CrossPipelineSets),
            static_cast<unsigned long long>(stats.DynamicSaved),
            static_cast<unsigned long long>(stats.ImageLookupsSaved),
            static_cast<unsigned long long>(stats.GeometryBindsSaved),
            static_cast<unsigned long long>(stats.PoolBindsSaved));
        stats = {};
        stats.Frame = desc.FrameId;
    }
    ++stats.Draws;
    stats.DirectMaterials += desc.DirectMaterial;
    stats.ComplexMaterials += desc.ComplexMaterial;
    const size_t poolIndex = frame.Used / mImpl->DescriptorSetsPerPool;
    // Earlier sets are already referenced by recorded commands. Retain their
    // pools and reuse every block only when this frame slot's fence has passed.
    if (poolIndex == frame.Pools.size() &&
        !mImpl->AddDescriptorPool(frame, *core, *device))
        return false;
    auto& descriptorPool = frame.Pools[poolIndex];

    nri::Buffer* uniformBuffer = nullptr;
    nri::Buffer* vertexBuffer = nullptr;
    if (mImpl->PreferOwnedUploads &&
        frame.UploadArena == nullptr)
        frame.UploadArena =
            std::make_unique<NriPicaUploadArena>();
    if (mImpl->PreferOwnedUploads &&
        !desc.VertexContentPersistent &&
        desc.UniformMappedMemory != nullptr &&
        desc.VertexMappedMemory != nullptr &&
        desc.UniformBufferSize <=
            std::numeric_limits<size_t>::max() &&
        desc.VertexBufferSize <=
            std::numeric_limits<size_t>::max() &&
        frame.UploadArena != nullptr &&
        (frame.UploadArena->Matches(
             desc.UniformBufferSize, desc.VertexBufferSize) ||
         frame.Used == 0U) &&
        frame.UploadArena->Configure(
            *core, *device, desc.UniformBufferSize,
            desc.VertexBufferSize)) {
        std::array<PicaNriUploadRange, kNriPicaUniformBindingCount> uniformRanges{};
        for (size_t index = 0; index < uniformRanges.size(); ++index) {
            uniformRanges[index] = {
                desc.Uniforms[index].Offset,
                desc.Uniforms[index].Size};
        }
        std::vector<PicaNriUploadRange> vertexRanges;
        vertexRanges.reserve(
            desc.VertexBindings.size() + (desc.Indexed ? 1U : 0U));
        for (const auto& binding : desc.VertexBindings)
            vertexRanges.push_back({binding.Offset, binding.Size});
        if (desc.Indexed) {
            vertexRanges.push_back({
                desc.IndexOffset,
                static_cast<uint64_t>(desc.VertexOrIndexCount) *
                    sizeof(uint16_t)});
        }
        uint64_t copiedBytes = 0;
        if (!frame.UploadArena->Copy(
                std::span<const uint8_t>(
                    desc.UniformMappedMemory,
                    static_cast<size_t>(desc.UniformBufferSize)),
                uniformRanges,
                std::span<const uint8_t>(
                    desc.VertexMappedMemory,
                    static_cast<size_t>(desc.VertexBufferSize)),
                vertexRanges, copiedBytes))
            return false;
        uniformBuffer = frame.UploadArena->UniformBuffer();
        vertexBuffer = frame.UploadArena->VertexBuffer();
        mImpl->LastDrawUploadsOwned = true;
        mImpl->LastDrawUploadBytes = copiedBytes;
    }
    if (uniformBuffer == nullptr || vertexBuffer == nullptr) {
        if (!mImpl->Interop->WrapBuffer(
                desc.UniformBuffer, desc.UniformBufferSize,
                desc.UniformMappedMemory) ||
            !mImpl->Interop->WrapBuffer(
                desc.VertexBuffer, desc.VertexBufferSize,
                desc.VertexMappedMemory))
            return false;
        uniformBuffer = mImpl->Interop->Buffer(desc.UniformBuffer);
        vertexBuffer = mImpl->Interop->Buffer(desc.VertexBuffer);
        if (uniformBuffer == nullptr || vertexBuffer == nullptr)
            return false;
    }

    std::array<nri::Descriptor*, kNriPicaUniformBindingCount> constantBuffers{};
    for (size_t index = 0; index < constantBuffers.size(); ++index) {
        const auto& source = desc.Uniforms[index];
        if (source.Size == 0U ||
            source.Offset > desc.UniformBufferSize ||
            source.Size > desc.UniformBufferSize - source.Offset)
            return false;
        auto& recent = frame.Recent[index];
        for (const auto& view : recent.Views) {
            if (view.Buffer == uniformBuffer && view.Offset == source.Offset && view.Size == source.Size) {
                constantBuffers[index] = view.View;
                ++stats.ViewsSaved;
                break;
            }
        }
        if (constantBuffers[index]) continue;
        // Optional, unused bindings may alias an existing uniform range.
        // Reuse its view too; only unique descriptors enter TransientViews.
        for (size_t previous = 0; previous < index; ++previous) {
            if (desc.Uniforms[previous].Offset == source.Offset &&
                desc.Uniforms[previous].Size == source.Size) {
                constantBuffers[index] = constantBuffers[previous];
                break;
            }
        }
        if (constantBuffers[index]) continue;
        nri::BufferViewDesc view{};
        view.buffer = uniformBuffer;
        view.type = nri::BufferView::CONSTANT_BUFFER;
        view.offset = source.Offset;
        view.size = source.Size;
        if (core->CreateBufferView(
                view, constantBuffers[index]) !=
                nri::Result::SUCCESS)
            return false;
        frame.TransientViews.push_back(constantBuffers[index]);
        recent.Views[recent.Next] = {uniformBuffer, source.Offset, source.Size, constantBuffers[index]};
        recent.Next = (recent.Next + 1) % recent.Views.size();
    }

    // Keep the source arena for seam data even when the optional NRI upload
    // arena owns the seven constant ranges. No second copy of geometry metadata.
    nri::Descriptor* seamBuffer = nullptr;
    if (desc.SeamGeometry.Size != 0) {
        if (!mImpl->Interop->WrapBuffer(desc.UniformBuffer, desc.UniformBufferSize, desc.UniformMappedMemory))
            return false;
        const auto seamRange = desc.SeamGeometry;
        if (seamRange.Offset > desc.UniformBufferSize ||
            seamRange.Size > desc.UniformBufferSize - seamRange.Offset)
            return false;
        nri::BufferViewDesc seamView{};
        seamView.buffer = mImpl->Interop->Buffer(desc.UniformBuffer);
        seamView.type = nri::BufferView::STRUCTURED_BUFFER;
        seamView.structureStride = 16;
        seamView.offset = seamRange.Offset;
        seamView.size = seamRange.Size;
        if (core->CreateBufferView(seamView, seamBuffer) != nri::Result::SUCCESS)
            return false;
        frame.TransientViews.push_back(seamBuffer);
    } else {
        // Binding 26 is in every set, and the always-available surface programs
        // declare it (they read it only when the draw's decisions select seam
        // softening). A draw without seam data binds a valid view instead of
        // leaving a statically used descriptor unwritten.
        if (frame.SeamFallback == nullptr || frame.SeamFallbackBuffer != desc.UniformBuffer) {
            if (desc.UniformBufferSize < 16U ||
                !mImpl->Interop->WrapBuffer(desc.UniformBuffer, desc.UniformBufferSize, desc.UniformMappedMemory))
                return false;
            nri::BufferViewDesc fallback{};
            fallback.buffer = mImpl->Interop->Buffer(desc.UniformBuffer);
            fallback.type = nri::BufferView::STRUCTURED_BUFFER;
            fallback.structureStride = 16;
            fallback.offset = 0;
            fallback.size = 16;
            nri::Descriptor* view = nullptr;
            if (core->CreateBufferView(fallback, view) != nri::Result::SUCCESS)
                return false;
            frame.TransientViews.push_back(view);
            frame.SeamFallback = view;
            frame.SeamFallbackBuffer = desc.UniformBuffer;
        }
        seamBuffer = frame.SeamFallback;
    }

    // Borrow the draw's bindings instead of copying eleven descriptions.
    static_assert(std::tuple_size_v<decltype(desc.PbrTextures)> == 4);
    const std::array<const NriPicaTextureBindingDesc*, kTextureSlotCount> textureSources{
        &desc.Textures[0], &desc.Textures[1], &desc.Textures[2],
        &desc.DirectionalShadowTexture, &desc.LightingLutTexture,
        &desc.PbrTextures[0], &desc.PbrTextures[1], &desc.PbrTextures[2], &desc.PbrTextures[3],
        &desc.PointShadowTexture, &desc.ContactShadowTexture};
    std::array<nri::Descriptor*, kTextureSlotCount> textures{};
    std::array<nri::Descriptor*, kTextureSlotCount> samplers{};
    for (size_t index = 0; index < textures.size(); ++index) {
        const auto& source = *textureSources[index];
        // Optional PBR and shadow slots often share the same fallback.
        // Only reuse already validated views from this very descriptor set.
        if (index && SameNativeSampledImage(source, *textureSources[index - 1])) {
            textures[index] = textures[index - 1];
        } else if (index >= 5 && SameNativeSampledImage(source, desc.DirectionalShadowTexture)) {
            textures[index] = textures[3];
        }
        if (textures[index]) {
            ++stats.ImageLookupsSaved;
        } else {
            if (source.Image == VK_NULL_HANDLE || source.Format == VK_FORMAT_UNDEFINED ||
                !source.Width || !source.Height || !source.MipLevels ||
                !mImpl->Interop->WrapTexture(source.Image, source.Format, VK_IMAGE_TYPE_2D,
                                             source.Usage, source.Width, source.Height, source.MipLevels))
                return false;
            textures[index] = mImpl->Interop->TextureView(source.Image, false);
            if (!textures[index]) return false;
        }
        const NriPicaSamplerKey key{
            source.MinFilter, source.MagFilter, source.MipmapMode,
            source.AddressU, source.AddressV, source.MipBias,
            source.MinLod, source.MaxLod, source.Integer, source.Anisotropy};
        // Consecutive draws mostly repeat each slot's sampler. Equal keys are
        // equivalent under the map's ordering, and map entries live until
        // Shutdown resets the whole Impl, so the remembered descriptor is the
        // one the lookup would return.
        auto& recent = mImpl->RecentSamplers[index];
        if (recent.second != nullptr && recent.first == key) {
            samplers[index] = recent.second;
            continue;
        }
        auto [sampler, inserted] =
            mImpl->Samplers.try_emplace(key, nullptr);
        if (inserted) {
            nri::SamplerDesc samplerDesc{};
            samplerDesc.filters = {
                ToNriFilter(source.MinFilter),
                ToNriFilter(source.MagFilter),
                source.MipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR
                    ? nri::Filter::LINEAR
                    : nri::Filter::NEAREST};
            samplerDesc.anisotropy = source.Anisotropy;
            samplerDesc.mipBias = source.MipBias;
            samplerDesc.mipMin = source.MinLod;
            samplerDesc.mipMax = source.MaxLod;
            samplerDesc.addressModes = {
                ToNriAddressMode(source.AddressU),
                ToNriAddressMode(source.AddressV),
                nri::AddressMode::REPEAT};
            samplerDesc.isInteger = source.Integer;
            if (core->CreateSampler(
                    *mImpl->Interop->Device(),
                    samplerDesc, sampler->second) !=
                    nri::Result::SUCCESS) {
                mImpl->Samplers.erase(sampler);
                return false;
            }
        }
        samplers[index] = sampler->second;
        recent = {key, sampler->second};
    }

    if (!mImpl->Interop->WrapTexture(
            desc.StorageImage, desc.StorageFormat, VK_IMAGE_TYPE_2D,
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            desc.StorageWidth, desc.StorageHeight, 1U))
        return false;
    nri::Descriptor* storage =
        mImpl->Interop->TextureView(desc.StorageImage, true);
    if (storage == nullptr)
        return false;

    nri::DescriptorSet* set =
        descriptorPool.Sets[frame.Used % mImpl->DescriptorSetsPerPool];
    auto& last = mImpl->Last;
    const bool sameRecording = desc.NativeGeometry && last.Command == command;
    const bool samePipeline = sameRecording && last.Pipeline == pipeline->second.get();
    // All owned pipelines use DescriptorLayout. Rebind the immutable set on
    // a switch, while restoring the pipeline, root constants and dynamic state.
    auto scope = NativeSetScope::Reset;
    if (sameRecording && last.Pool == descriptorPool.Pool) {
        if (samePipeline) scope = NativeSetScope::SamePipeline;
        else if (mImpl->ReuseSetsAcrossPipelines) scope = NativeSetScope::SharedLayout;
    }
    // Key by shader binding, including the storage image and seam view.
    // Build the 31 range writes only on a miss. Never write into a live set.
    const auto resources = std::to_array<const nri::Descriptor*>({
        constantBuffers[0], textures[0], textures[1], textures[2], constantBuffers[1], storage, constantBuffers[2],
        samplers[0], samplers[1], samplers[2], textures[3], samplers[3], constantBuffers[3], textures[4], samplers[4],
        constantBuffers[4], constantBuffers[5], constantBuffers[6], textures[5], textures[6], textures[7],
        samplers[5], samplers[6], samplers[7], textures[8], samplers[8], seamBuffer,
        textures[9], samplers[9], textures[10], samplers[10],
    });
    const auto selected = last.Sets.Select(scope, resources, set, mImpl->RebindSets);
    if (selected.Write) {
        std::array<nri::UpdateDescriptorRangeDesc, kPicaNriDescriptorBindings.size()> updates;
        for (uint32_t range = 0; range < updates.size(); ++range)
            updates[range] = {set, range, 0, &resources[kPicaNriDescriptorBindings[range].Binding], 1};
        ++frame.Used;
        core->UpdateDescriptorRanges(updates.data(), static_cast<uint32_t>(updates.size()));
    } else {
        ++stats.SetsSaved;
        stats.SetsRebound += selected.Bind;
        stats.CrossPipelineSets += !samePipeline;
    }
    if (!samePipeline || last.Pool != descriptorPool.Pool)
        core->CmdSetDescriptorPool(*command, *descriptorPool.Pool);
    else if (selected.Write) ++stats.PoolBindsSaved;
    if (!samePipeline) {
        core->CmdSetPipelineLayout(*command, nri::BindPoint::GRAPHICS, *mImpl->DescriptorLayout);
        core->CmdSetPipeline(*command, *pipeline->second);
    } else {
        ++stats.BindsSaved;
    }
    if (!samePipeline) {
        const auto use = mImpl->OwnedPipelineUsesBlendConstants.find(desc.PipelineId);
        last.UsesBlend = use != mImpl->OwnedPipelineUsesBlendConstants.end() && use->second;
    }
    const bool dynamicRate = PicaVrs::Dynamic();
    const auto changed = last.Dynamic.Update(samePipeline, last.UsesBlend, desc.BlendConstants,
                                             desc.StencilTest, desc.StencilReference, dynamicRate, desc.ShadingRate);
    stats.DynamicSaved += (last.UsesBlend && !changed.Blend) + (desc.StencilTest && !changed.Stencil) +
                          (dynamicRate && !changed.Rate);
    if (changed.Rate) {
        const nri::ShadingRateDesc rate{
            desc.ShadingRate == PicaVrs::kRate4x4   ? nri::ShadingRate::FRAGMENT_SIZE_4X4
            : desc.ShadingRate == PicaVrs::kRate2x2 ? nri::ShadingRate::FRAGMENT_SIZE_2X2
                                                    : nri::ShadingRate::FRAGMENT_SIZE_1X1,
            nri::ShadingRateCombiner::KEEP, nri::ShadingRateCombiner::KEEP};
        core->CmdSetShadingRate(*command, rate);
    }
    const nri::SetDescriptorSetDesc setDesc{ 0, selected.Handle, nri::BindPoint::GRAPHICS };
    if (selected.Bind)
        core->CmdSetDescriptorSet(*command, setDesc);
    const nri::SetRootConstantsDesc root{
        0, desc.RootConstants.data(),
        static_cast<uint32_t>(
            desc.RootConstants.size() * sizeof(float))};
    if (!samePipeline || std::memcmp(&last.Root, &desc.RootConstants, sizeof(last.Root)))
        core->CmdSetRootConstants(*command, root);
    const nri::Viewport viewport{
        desc.Viewport.x, desc.Viewport.y,
        desc.Viewport.width, desc.Viewport.height,
        desc.Viewport.minDepth, desc.Viewport.maxDepth, true};
    const nri::Rect scissor{
        static_cast<int16_t>(std::clamp(
            desc.Scissor.offset.x,
            static_cast<int32_t>(
                std::numeric_limits<int16_t>::min()),
            static_cast<int32_t>(
                std::numeric_limits<int16_t>::max()))),
        static_cast<int16_t>(std::clamp(
            desc.Scissor.offset.y,
            static_cast<int32_t>(
                std::numeric_limits<int16_t>::min()),
            static_cast<int32_t>(
                std::numeric_limits<int16_t>::max()))),
        static_cast<nri::Dim_t>(desc.Scissor.extent.width),
        static_cast<nri::Dim_t>(desc.Scissor.extent.height)};
    if (!samePipeline || std::memcmp(&last.Viewport, &desc.Viewport, sizeof(last.Viewport)))
        core->CmdSetViewports(*command, &viewport, 1);
    if (!samePipeline || std::memcmp(&last.Scissor, &desc.Scissor, sizeof(last.Scissor)))
        core->CmdSetScissors(*command, &scissor, 1);
    last.Command = desc.NativeGeometry ? command : nullptr;
    last.Pipeline = pipeline->second.get();
    last.Pool = descriptorPool.Pool;
    last.Root = desc.RootConstants;
    last.Viewport = desc.Viewport;
    last.Scissor = desc.Scissor;
    if (changed.Blend) {
        const nri::Color32f blend{
            desc.BlendConstants[0], desc.BlendConstants[1],
            desc.BlendConstants[2], desc.BlendConstants[3]};
        core->CmdSetBlendConstants(*command, blend);
    }
    if (changed.Stencil) {
        core->CmdSetStencilReference(
            *command, desc.StencilReference,
            desc.StencilReference);
    }
    if (!samePipeline || last.GeometryBuffer != vertexBuffer) last.Geometry.Reset();
    last.GeometryBuffer = vertexBuffer;
    if (desc.NativeGeometry) {
        const NativeWorldGeometry mesh{desc.VertexBindings, desc.VertexBufferSize,
                                       desc.IndexOffset, desc.VertexOrIndexCount,
                                       desc.BaseVertex, desc.Indexed};
        if (mesh.CanEncode()) {
            // All material, viewport and target state is already bound.
            // Emit precisely one draw using the live upload arena.
            std::array<nri::VertexBufferDesc, 16> streams;
            mesh.ForEachRun([&](auto run) {
                if (!last.Geometry.Update(run)) {
                    ++stats.GeometryBindsSaved;
                    return;
                }
                uint32_t count = 0;
                for (const auto& stream : run)
                    streams[count++] = {vertexBuffer, stream.Offset, stream.Stride};
                core->CmdSetVertexBuffers(*command, run.front().Binding, streams.data(), count);
            });
            ++stats.Native;
            if (mesh.Indexed) {
                if (last.Geometry.UpdateIndex(mesh.IndexOffset))
                    core->CmdSetIndexBuffer(*command, *vertexBuffer, mesh.IndexOffset, nri::IndexType::UINT16);
                else ++stats.GeometryBindsSaved;
                core->CmdDrawIndexed(*command, {mesh.Count, 1U, 0U, mesh.BaseVertex, 0U});
            } else {
                core->CmdDraw(*command, {mesh.Count, 1U, 0U, 0U});
            }
            static const bool reported = [] {
                std::fprintf(stderr, "TRIAEVUM_HNR native_geometry=active\n");
                return true;
            }();
            (void)reported;
            return true;
        }
    }
    last.Geometry.Reset();
    for (const auto& binding : desc.VertexBindings) {
        if (!binding.Size || !binding.Stride || binding.Offset > desc.VertexBufferSize ||
            binding.Size > desc.VertexBufferSize - binding.Offset)
            return false;
        const nri::VertexBufferDesc vertex{vertexBuffer, binding.Offset, binding.Stride};
        core->CmdSetVertexBuffers(*command, binding.Binding, &vertex, 1);
    }
    if (desc.Indexed) {
        const uint64_t indexBytes =
            static_cast<uint64_t>(desc.VertexOrIndexCount) *
            sizeof(uint16_t);
        if (desc.IndexOffset > desc.VertexBufferSize ||
            indexBytes >
                desc.VertexBufferSize - desc.IndexOffset)
            return false;
        core->CmdSetIndexBuffer(
            *command, *vertexBuffer, desc.IndexOffset,
            nri::IndexType::UINT16);
        const nri::DrawIndexedDesc draw{
            desc.VertexOrIndexCount, 1U, 0U,
            desc.BaseVertex, 0U};
        core->CmdDrawIndexed(*command, draw);
    } else {
        const nri::DrawDesc draw{
            desc.VertexOrIndexCount, 1U, 0U, 0U};
        core->CmdDraw(*command, draw);
    }
    return true;
#endif
}

bool NriPicaPipelineBridge::DrawBoundGeometry(const NriPicaOwnedDrawDesc& desc) {
    InvalidateDrawState();
#ifndef ENABLE_RENDERER3DS_NRI
    (void)desc;
    return false;
#else
    if (!OwnedDrawsEnabled()) return false;
    const auto pipeline = mImpl->OwnedPipelines.find(desc.PipelineId);
    if (pipeline == mImpl->OwnedPipelines.end()) return false;
    auto* core = mImpl->Interop->Core();
    auto* command = mImpl->Interop->CommandBuffer(desc.FrameIndex);
    if (!core || !command) return false;
    core->CmdSetPipeline(*command, *pipeline->second);
    if (desc.Indexed) {
        core->CmdDrawIndexed(*command, {desc.VertexOrIndexCount, 1U, 0U, desc.BaseVertex, 0U});
    } else {
        core->CmdDraw(*command, {desc.VertexOrIndexCount, 1U, 0U, 0U});
    }
    return true;
#endif
}

bool NriPicaPipelineBridge::Bind(
    uint32_t frameIndex, VkPipeline pipeline) {
    InvalidateDrawState();
#ifndef ENABLE_RENDERER3DS_NRI
    (void)frameIndex;
    (void)pipeline;
    return false;
#else
    if (!Available() || pipeline == VK_NULL_HANDLE) return false;
    auto [it, inserted] =
        mImpl->Pipelines.try_emplace(pipeline, nullptr);
    if (inserted) {
        it->second = mImpl->Interop->WrapGraphicsPipeline(pipeline);
        if (it->second == nullptr) {
            mImpl->Pipelines.erase(it);
            return false;
        }
    }
    return mImpl->Interop->CmdSetPipeline(frameIndex, it->second);
#endif
}

void NriPicaPipelineBridge::ForgetOwned(NriPicaPipelineId pipelineId) {
    InvalidateDrawState();
#ifdef ENABLE_RENDERER3DS_NRI
    mImpl->FailedOwned.erase(pipelineId);
    if (const auto pending = mImpl->PendingOwned.find(pipelineId); pending != mImpl->PendingOwned.end()) {
        // The creation continues for the other ids that asked for it.
        auto& ids = pending->second->Ids;
        ids.erase(std::remove(ids.begin(), ids.end(), pipelineId), ids.end());
        mImpl->PendingOwned.erase(pending);
    }
    if (const auto owned = mImpl->OwnedPipelines.find(pipelineId);
        owned != mImpl->OwnedPipelines.end()) {
        mImpl->OwnedPipelines.erase(owned);
        mImpl->OwnedPipelineUsesBlendConstants.erase(pipelineId);
        mImpl->OwnedPipelineObjects.Prune();
    }
#else
    (void)pipelineId;
#endif
}

void NriPicaPipelineBridge::Forget(VkPipeline pipeline) {
#ifdef ENABLE_RENDERER3DS_NRI
    const auto found = mImpl->Pipelines.find(pipeline);
    if (found == mImpl->Pipelines.end()) return;
    mImpl->Interop->DestroyPipelineWrapper(found->second);
    mImpl->Pipelines.erase(found);
#else
    (void)pipeline;
#endif
}

void NriPicaPipelineBridge::Reset() {
    InvalidateDrawState();
#ifdef ENABLE_RENDERER3DS_NRI
    CompleteAllPendingPipelines();
    if (mImpl->Interop != nullptr) {
        for (auto& [_, pipeline] : mImpl->Pipelines)
            mImpl->Interop->DestroyPipelineWrapper(pipeline);
    }
    mImpl->Pipelines.clear();
    mImpl->OwnedPipelines.clear();
    mImpl->OwnedPipelineObjects.Clear();
    mImpl->OwnedPipelineIdentity.Clear();
    mImpl->OwnedPipelineUsesBlendConstants.clear();
#endif
}

void NriPicaPipelineBridge::Shutdown() {
    Reset();
#ifdef ENABLE_RENDERER3DS_NRI
    if (mImpl->Interop != nullptr) {
        nri::CoreInterface* core = mImpl->Interop->Core();
        for (auto& frame : mImpl->Frames) {
            for (nri::Descriptor* view : frame.TransientViews)
                core->DestroyDescriptor(view);
            frame.UploadArena.reset();
            for (const auto& block : frame.Pools)
                if (block.Pool != nullptr) core->DestroyDescriptorPool(block.Pool);
        }
        for (auto& [_, sampler] : mImpl->Samplers)
            core->DestroyDescriptor(sampler);
        if (mImpl->DescriptorLayout != nullptr)
            core->DestroyPipelineLayout(mImpl->DescriptorLayout);
        mImpl->DescriptorLayout = nullptr;
        if (mImpl->PipelineCache != nullptr)
            core->DestroyPipelineCache(mImpl->PipelineCache);
        mImpl->PipelineCache = nullptr;
    }
#endif
    mImpl = std::make_unique<Impl>();
    mImpl->Reason = "NRI PICA pipeline bridge is not initialized";
}

bool NriPicaPipelineBridge::Available() const {
    return mImpl->Interop != nullptr && mImpl->Reason.empty() &&
           DescriptorLayoutOwnedByNri();
}
bool NriPicaPipelineBridge::DescriptorLayoutOwnedByNri() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->DescriptorLayout != nullptr;
#else
    return false;
#endif
}
bool NriPicaPipelineBridge::DescriptorsOwnedByNri() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return !mImpl->Frames.empty() &&
           std::all_of(
               mImpl->Frames.begin(), mImpl->Frames.end(),
               [](const Impl::FrameDescriptors& frame) {
                   return !frame.Pools.empty();
               });
#else
    return false;
#endif
}
bool NriPicaPipelineBridge::OwnedDrawsEnabled() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->OwnedDraws && DescriptorsOwnedByNri();
#else
    return false;
#endif
}
bool NriPicaPipelineBridge::LastDrawUploadsOwnedByNri() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->LastDrawUploadsOwned;
#else
    return false;
#endif
}
uint64_t NriPicaPipelineBridge::LastDrawUploadedBytes() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->LastDrawUploadBytes;
#else
    return 0U;
#endif
}
bool NriPicaPipelineBridge::OwnedPipelineReady(
    NriPicaPipelineId pipelineId) const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->OwnedPipelines.contains(pipelineId);
#else
    (void)pipelineId;
    return false;
#endif
}
size_t NriPicaPipelineBridge::OwnedPipelineCount() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->OwnedPipelines.size();
#else
    return 0U;
#endif
}
size_t NriPicaPipelineBridge::WrappedPipelineCount() const {
#ifdef ENABLE_RENDERER3DS_NRI
    return mImpl->Pipelines.size();
#else
    return 0U;
#endif
}
const std::string&
NriPicaPipelineBridge::UnavailableReason() const {
    return mImpl->Reason;
}

} // namespace Fast::Renderer3ds

#endif
