// Standalone so the same memory contracts can run on an Android device without a title.
#include "fast/renderer3ds/mobile_memory.h"
#include "fast/renderer3ds/pica_nri_upload.h"
#include "fast/renderer3ds/vulkan_pipeline_cache_store.h"
#include "fast/extension/pica_geometry_registry.h"
#include "fast/extension/pica_nri_texture_upload.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>

#ifdef TEST_COLOR_TILES
#include "fast/extension/pica_color_upload.h"
#include "oot3d/renderer/pica_texture_decode.h"
namespace Oot3d::Renderer {
bool DecodeScalar(uint8_t, uint16_t, uint16_t, std::span<const uint8_t>, std::vector<uint8_t>&, std::string*);
}

static void CheckColorTiles() {
    using namespace Oot3d::Renderer;
    Fast::Renderer3ds::PicaPreparationQueue queue(1);
    uint32_t seed = 131;
    for (uint8_t format = 0; format <= 4; ++format) {
        for (auto [w,h] : {std::pair{8,8}, {16,32}, {256,200}, {32,64}, {9,13}, {1,1}, {256,256}, {256,264}}) {
            const unsigned bpp = format == 0 ? 4 : format == 1 ? 3 : 2;
            std::vector<uint8_t> data(((w + 7) & ~7) * ((h + 7) & ~7) * bpp + 1);
            for (auto& v : data) {
                seed = seed * 1664525U + 1013904223U;
                v = seed >> 24;
            }
            // Deliberately unaligned. Exercise every 16-bit input value.
            if (w == 256 && h == 256 && bpp == 2)
                for (unsigned i = 0; i < 65536; ++i) {
                    data[1 + 2*i] = i;
                    data[2 + 2*i] = i >> 8;
                }
            for (unsigned trim : {0U, 1U, 7U}) {
                const auto bytes = std::span(data).subspan(1, data.size() - 1 - trim);
                std::vector<uint8_t> reference, output;
                std::string a, b;
                const auto ok = DecodeScalar(format, w, h, bytes, reference, &a);
                assert(DecodePicaTextureRgba8(format, w, h, bytes, output, &b) == ok);
                assert(reference == output && a == b);
                std::vector<uint8_t> chain{123};
                uint64_t splits = 0;
                const bool appended = Fast::Extension::AppendColorMip(format, w, h, bytes, chain, &queue, &splits);
                assert(splits == unsigned(appended && w * h >= 256 * 256));
                std::vector<uint8_t> serial{123};
                assert(Fast::Extension::AppendColorMip(format, w, h, bytes, serial, nullptr) == appended);
                assert(chain == serial);
                assert(appended == (ok && ((w | h) & 7) == 0));
                assert(chain.front() == 123 && chain.size() == 1 + (appended ? reference.size() : 0));
                if (appended) assert(std::equal(reference.begin(), reference.end(), chain.begin() + 1));
            }
        }
    }
    std::puts("ARM64 texture decode matches scalar reference");
}
#endif

using namespace Fast::Renderer3ds;
namespace Ext = Fast::Extension;

static void CheckMemory() {
    VkPhysicalDeviceMemoryProperties props{};
    props.memoryTypeCount = 4;
    const auto local = kMappedUpload | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    props.memoryTypes[0].propertyFlags = kMappedUpload;
    props.memoryTypes[1].propertyFlags = local | VK_MEMORY_PROPERTY_PROTECTED_BIT;
    props.memoryTypes[2].propertyFlags = local | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    props.memoryTypes[3].propertyFlags = local;
    assert(SharedUploadType(props, 15, kMappedUpload) == 3);
    assert(!SharedUploadType(props, 7, kMappedUpload));
    assert(!SharedUploadType(props, 15, VK_MEMORY_PROPERTY_HOST_CACHED_BIT));
    props.memoryTypes[0].propertyFlags = local | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    assert(SharedUploadType(props, 15, kMappedUpload | VK_MEMORY_PROPERTY_HOST_CACHED_BIT) == 0);
    assert(!SharedUploadType(props, 8, kMappedUpload | VK_MEMORY_PROPERTY_HOST_CACHED_BIT));
    std::array<uint8_t, 16> bytes{};
    RecentUniform<16> last;
    assert(!last.Matches(32, bytes));
    last.Remember(16, bytes, 7);
    assert(last.Matches(32, bytes, 7));
    assert(!last.Matches(31, bytes, 7));
    assert(!last.Matches(32, bytes, 2));
    bytes.back() = 1;
    assert(!last.Matches(32, bytes, 7));
    last.Remember(0, std::array<uint8_t, 17>{});
    assert(!last.Matches(32, bytes));
    last.Remember(0, bytes);
    last.Reset();
    assert(!last.Matches(32, bytes));
    FrameUploadHistory<16, 3> history;
    history.Remember(0, bytes, 7);
    assert(history.Find(16, bytes, 7) == 0);
    assert(!history.Find(15, bytes, 7) && !history.Find(16, bytes, 1));
    auto other = bytes;
    other[4] ^= 1; // Same sampled tag, different payload.
    history.Remember(16, other, 7);
    assert(history.Find(32, bytes, 7) == 0);
    assert(history.Find(32, other, 7) == 16);
    history.Remember(32, other, 2);
    history.Remember(48, bytes, 3);
    assert(!history.Find(64, bytes, 7) && history.Find(64, bytes, 3) == 48);
    history.Remember(64, std::array<uint8_t, 17>{});
    assert(!history.Find(81, std::array<uint8_t, 17>{}));
    history.Reset();
    assert(!history.Find(64, other, 2) && !history.Find(64, bytes, 3));
    uint32_t idle = 0;
    for (int i = 0; i < 299; ++i) assert(!TrimVertexArena(kDefaultArenaBytes, 0, idle));
    assert(!TrimVertexArena(kDefaultArenaBytes, kMobileArenaBytes, idle) && idle == 0);
    for (int i = 0; i < 299; ++i) assert(!TrimVertexArena(kDefaultArenaBytes, 32, idle));
    assert(TrimVertexArena(kDefaultArenaBytes, 32, idle));
    assert(FitsUpload(128, 32, 96) && !FitsUpload(128, UINT64_MAX, 32));
    assert(!FitsUpload(128, 32, UINT64_MAX));
}

static void CheckUploads() {
    std::array<uint8_t, 64> source{}, target{};
    for (size_t i = 0; i < source.size(); ++i) source[i] = uint8_t(i + 1);
    PicaNriUploadRange ranges[] = {{4, 16}, {4, 16}, {6, 3}, {32, 8}};
    uint64_t bytes = 0;
    assert(CopyPicaNriUploadRanges(source, target, ranges, &bytes) && bytes == 24);
    assert(target[3] == 0 && target[4] == 5 && target[19] == 20 && target[20] == 0 && target[39] == 40);
    const auto before = target;
    ranges[3] = {UINT64_MAX, 2};
    source[5] = 0;
    assert(!CopyPicaNriUploadRanges(source, target, ranges, &bytes) && !bytes && target == before);
    for (uint32_t alignment : {1U, 16U}) {
        target.fill(0xaa);
        auto plan = Ext::PlanPicaNriTextureUpload(1, target.size(), 3, 3, 4, alignment, 16);
        assert(plan && plan->Offset == 16);
        assert(Ext::PackPicaNriTextureUpload(std::span(source).first(36), 3, 3, 4, *plan, target));
        for (int y = 0; y < 3; ++y) {
            const auto* row = target.data() + plan->Offset + y * plan->RowPitch;
            assert(std::memcmp(row, source.data() + y * 12, 12) == 0);
            if (alignment == 16) assert(row[12] == 0xaa);
        }
    }
}

static void CheckMipChain() {
    std::array<Ext::PicaNriMipUpload, 3> levels;
    std::array<uint8_t, 72> source{};
    for (size_t i = 0; i < source.size(); ++i)
        source[i] = static_cast<uint8_t>(i);
    std::array<uint8_t, 160> staging;
    auto pixels = std::span(source);
    // 5x3, 2x1, 1x1. Host rows are tight. Staging starts at byte 16 and
    // reserves 96 + 16 + 16 bytes with alignment.
    for (size_t split : { 60U, 72U }) {
        staging.fill(0xff);
        assert(Ext::PlanPicaNriMipChain(levels, 5, 3, pixels.first(split), pixels.subspan(split), 1, 144, 16, 16));
        assert(levels[0].Layout.Offset == 16 && levels[1].Layout.Offset == 112 && levels[2].Layout.RequiredSize == 144);
        size_t consumed = 0;
        for (const auto& level : levels) {
            assert(Ext::PackPicaNriTextureUpload(level.Pixels, level.Width, level.Height, 4, level.Layout, staging));
            for (uint32_t y = 0; y < level.Height; ++y) {
                auto start = level.Layout.Offset + y * level.Layout.RowPitch;
                for (unsigned x = 0; x < level.Width * 4; ++x)
                    assert(staging[start + x] == source[consumed++]);
                assert(staging[start + level.Width * 4] == 0xff);
            }
        }
        assert(consumed == source.size() && staging[15] == 0xff && staging[144] == 0xff);
    }
    assert(!Ext::PlanPicaNriMipChain(levels, 5, 3, pixels, {}, 1, 143, 16, 16));
    assert(!Ext::PlanPicaNriMipChain(levels, 5, 3, pixels.first(71), {}, 1, 144, 16, 16));
    assert(!Ext::PlanPicaNriMipChain(levels, 5, 3, pixels.first(61), pixels.subspan(61), 1, 144, 16, 16));
    assert(!Ext::PlanPicaNriMipChain(levels, 2, 2, pixels, {}, 0, 160, 1, 1));
    assert(!Ext::PlanPicaNriMipChain(levels, 0, 32, pixels, {}, 0, 160, 1, 1));
    assert(!Ext::PlanPicaNriMipChain(levels, UINT32_MAX, UINT32_MAX, pixels, {}, 0, UINT64_MAX, 1, 1));
    assert(Ext::PlanPicaNriMipChain(levels, 1, 4, pixels.first(28), {}, 0, 28, 1, 1));
}

static void CheckGeometry() {
    Ext::PicaGeometryRegistry registry;
    std::array<uint8_t, 96> raw{};
    for (size_t i = 0; i < raw.size(); ++i) raw[i] = uint8_t(i);
    const uint8_t indices[] = {2, 1, 0};
    for (auto scalar : {PicaNriVertexScalar::Float, PicaNriVertexScalar::SignedByte,
                        PicaNriVertexScalar::UnsignedByte, PicaNriVertexScalar::SignedShort}) {
        for (uint8_t components = 1; components <= 4; ++components) {
            PicaNriSourceVertexStream streams[] = {{{0, 16, false}, raw}, {{3, 16, false}, raw}};
            PicaNriSourceVertexAttribute attrs[] = {{1, 3, scalar, components, 0},
                {0, 0, PicaNriVertexScalar::Float, 4, 0}};
            Ext::PicaGeometryRequest request{3, 1, false, 1, streams, attrs, indices, true, false, 3, true};
            const auto* g = registry.Resolve(request).Geometry;
            assert(g && g->PackedValid && g->PackedBindings.size() == 2);
            auto layout = g->Layout;
            raw[0] ^= 1;
            g = registry.Resolve(request).Geometry;
            assert(g && layout && g->Layout == layout && g->PackedValid);
            assert(g->Payload[g->SourceBindings[0].Offset] == raw[0]);
            assert(g->PackedBindings[0].Offset == g->SourceBindings[0].Offset);
            if (components == 4 && scalar == PicaNriVertexScalar::Float)
                assert(g->Payload.size() == 2 * raw.size() + 6);
            std::vector<PicaNriPackedVertexStream> ref;
            assert(Ext::BuildPicaNriPackedVertexStreams(streams, attrs, ref));
            for (size_t i = 0; i < ref.size(); ++i) {
                auto& binding = g->PackedBindings[i];
                assert(binding.Size == ref[i].Bytes.size());
                assert(std::memcmp(ref[i].Bytes.data(), g->Payload.data() + binding.Offset, binding.Size) == 0);
            }
            uint16_t expected[] = {2, 1, 0};
            assert(std::memcmp(expected, g->Payload.data() + g->IndexOffset, sizeof(expected)) == 0);
            attrs[0].ByteOffset = UINT32_MAX;
            g = registry.Resolve(request).Geometry;
            assert(g && g->Layout != layout && !g->PackedValid && g->PackedBindings.empty() && g->SourceBindings.size() == 2);
        }
    }
}

static void CheckCache(const std::filesystem::path& path) {
    VulkanPipelineCacheHeader key;
    std::vector<uint8_t> payload(524291, 42);
    payload.back() = 17;
    assert(StorePipelineCacheData(path, key, payload));
    PipelineCacheInput data;
    assert(LoadPipelineCacheInput(path, key, data, payload.size()));
    assert(std::ranges::equal(data.View(), payload));
    assert(!LoadPipelineCacheInput(path, key, data, payload.size() - 1) && data.View().empty());
    ++key.DriverVersion;
    assert(!LoadPipelineCacheInput(path, key, data, payload.size()));
    --key.DriverVersion;
    std::fstream(path, std::ios::binary | std::ios::in | std::ios::out).seekp(-1, std::ios::end).put(0);
    assert(!LoadPipelineCacheInput(path, key, data, payload.size()) && !data.Bytes);
    std::filesystem::resize_file(path, 59);
    assert(!LoadPipelineCacheInput(path, key, data, payload.size()));
    std::filesystem::remove(path);
}

int main(int argc, char** argv) {
    std::array<VertexContent, 2> slots{};
    assert(!slots[0].Matches(0, 12, 1));
    slots[0] = { 0, 12, 1 };
    assert(slots[0].Matches(0, 12, 1) && !slots[1].Matches(0, 12, 1));
    slots[1] = { 0, 24, 2 };
    assert(!slots[0].Matches(0, 24, 2) && !slots[1].Matches(1, 24, 2));
    assert(!slots[0].Matches(0, 12, 2) && slots[1].Matches(0, 24, 2));
    assert(argc == 2 && !std::filesystem::exists(argv[1]));
#ifdef TEST_COLOR_TILES
    CheckColorTiles();
#endif
    CheckMemory();
    CheckUploads();
    CheckMipChain();
    CheckGeometry();
    CheckCache(argv[1]);
    std::puts("UMA memory selection, uploads, geometry and cache validation: ok");
}
