#include "fast/backends/gpu_copy_image_pool.h"
#include <iostream>
#include <random>
#include <stdexcept>

using namespace Fast;

static void Require(bool value, const char* message) {
    if (!value) {
        std::cerr << message << std::endl;
        throw std::runtime_error(message);
    }
}

static GpuCopyImagePoolKey Key(uint32_t width, uint32_t height, uint32_t usage = 0x24U,
                               uint32_t allocator = 1U) {
    GpuCopyImagePoolKey key;
    key.Width = width;
    key.Height = height;
    key.Format = 37U;  // VK_FORMAT_R8G8B8A8_UNORM
    key.Usage = usage;
    key.MipLevels = 1U;
    key.Layers = 1U;
    key.Allocator = allocator;
    return key;
}

static void KeyEquality() {
    Require(Key(256, 200) == Key(256, 200), "identical keys compare equal");
    Require(!(Key(256, 200) == Key(200, 256)), "extent is part of the key");
    Require(!(Key(64, 64, 0x24U) == Key(64, 64, 0x25U)), "usage is part of the key");
    Require(!(Key(64, 64, 0x24U, 1U) == Key(64, 64, 0x24U, 2U)), "allocator is part of the key");
    auto mips = Key(64, 64);
    mips.MipLevels = 2U;
    Require(!(mips == Key(64, 64)), "mip count is part of the key");
    auto layers = Key(64, 64);
    layers.Layers = 6U;
    Require(!(layers == Key(64, 64)), "layer count is part of the key");
    auto format = Key(64, 64);
    format.Format = 44U;
    Require(!(format == Key(64, 64)), "format is part of the key");

    GpuCopySamplerKey a;
    GpuCopySamplerKey b;
    Require(a == b && GpuCopySamplerKeyHash{}(a) == GpuCopySamplerKeyHash{}(b),
            "equal sampler keys hash equal");
    b.MaxAnisotropyBits = 1U;
    Require(!(a == b), "anisotropy is part of the sampler key");
}

static void ReuseOnlyExactKey() {
    GpuCopyImagePool<int> pool;
    int out = 0;
    Require(!pool.Acquire(Key(32, 64), out), "empty pool misses");
    Require(pool.Stats().Created == 1U, "a miss counts as a creation");
    Require(pool.Release(Key(32, 64), 7, 32 * 64 * 4, 10).empty(), "release is accepted");
    Require(pool.Entries() == 1U && pool.Bytes() == 32U * 64U * 4U, "pool holds the image");
    Require(!pool.Acquire(Key(64, 32), out), "a different extent is not reused");
    Require(pool.Acquire(Key(32, 64), out) && out == 7, "the same key is reused");
    Require(pool.Stats().Reused == 1U && pool.Stats().Created == 2U, "reuse and miss counted");
    Require(pool.Entries() == 0U && pool.Bytes() == 0U, "an acquired image leaves the pool");
    Require(!pool.Acquire(Key(32, 64), out), "one image is handed out once");
}

static void MostRecentFirst() {
    GpuCopyImagePool<int> pool;
    pool.Release(Key(8, 8), 1, 256, 1);
    pool.Release(Key(8, 8), 2, 256, 2);
    int out = 0;
    Require(pool.Acquire(Key(8, 8), out) && out == 2, "the most recently released image is reused");
    Require(pool.Acquire(Key(8, 8), out) && out == 1, "then the older one");
}

static void EntryAndByteBounds() {
    GpuCopyImagePoolLimits limits;
    limits.MaxEntries = 2;
    limits.MaxBytes = 1000;
    GpuCopyImagePool<int> pool(limits);
    Require(pool.Release(Key(1, 1), 1, 100, 1).empty(), "first fits");
    Require(pool.Release(Key(1, 1), 2, 100, 1).empty(), "second fits");
    auto evicted = pool.Release(Key(1, 1), 3, 100, 1);
    Require(evicted.size() == 1U && evicted[0].Value == 1, "entry bound evicts the oldest");
    Require(pool.Entries() == 2U && pool.Stats().Trimmed == 1U, "entry bound holds");
    evicted = pool.Release(Key(2, 2), 4, 900, 1);
    Require(evicted.size() == 1U && evicted[0].Value == 2,
            "byte bound evicts oldest first until it fits");
    Require(pool.Bytes() == 1000U && pool.Entries() == 2U, "byte bound holds at the limit");
    evicted = pool.Release(Key(1, 1), 6, 950, 1);
    Require(evicted.size() == 2U && evicted[0].Value == 3 && evicted[1].Value == 4,
            "a byte overflow can evict several entries");
    Require(pool.Bytes() == 950U && pool.Entries() == 1U, "only the newest remains");
    evicted = pool.Release(Key(4, 4), 5, 2000, 1);
    Require(evicted.size() == 1U && evicted[0].Value == 5 && pool.Stats().Rejected == 1U,
            "an image larger than the pool is returned for destruction");
    Require(pool.Stats().PeakBytes <= limits.MaxBytes, "peak never exceeds the bound");
}

static void IdleTrimAndReleaseAll() {
    GpuCopyImagePoolLimits limits;
    limits.MaxIdleFrames = 10;
    GpuCopyImagePool<int> pool(limits);
    pool.Release(Key(1, 1), 1, 4, 100);
    pool.Release(Key(2, 2), 2, 16, 105);
    Require(pool.Trim(110).empty(), "nothing is idle yet");
    auto evicted = pool.Trim(111);
    Require(evicted.size() == 1U && evicted[0].Value == 1, "idle entries are trimmed");
    Require(pool.Entries() == 1U && pool.Bytes() == 16U, "trim updates the bytes");
    evicted = pool.ReleaseAll();
    Require(evicted.size() == 1U && evicted[0].Value == 2, "release all returns everything");
    Require(pool.Entries() == 0U && pool.Bytes() == 0U, "pool is empty after release all");
    Require(pool.Stats().Trimmed == 2U, "trim and release all are counted");
}

static void Disabled() {
    GpuCopyImagePool<int> pool;
    pool.SetEnabled(false);
    auto evicted = pool.Release(Key(1, 1), 9, 4, 1);
    Require(evicted.size() == 1U && evicted[0].Value == 9, "a disabled pool destroys at once");
    int out = 0;
    Require(!pool.Acquire(Key(1, 1), out), "a disabled pool never reuses");
}

static void Coverage() {
    Require(GpuCopyRectsCoverExactly(4, 4, {{0, 0, 4, 4}}), "one full rect covers");
    Require(GpuCopyRectsCoverExactly(4, 4, {{0, 0, 4, 2}, {0, 2, 4, 2}}), "two halves cover");
    Require(!GpuCopyRectsCoverExactly(4, 4, {{0, 0, 4, 2}, {0, 1, 4, 2}}),
            "overlapping rects with the full texel count still leave a gap");
    Require(!GpuCopyRectsCoverExactly(4, 4, {{0, 0, 4, 3}}), "a partial rect does not cover");
    Require(GpuCopyRectsCoverExactly(4, 4, {{0, 0, 9, 9}}), "rects are clamped to the extent");
    Require(!GpuCopyRectsCoverExactly(0, 4, {{0, 0, 4, 4}}), "an empty extent never covers");
}

static void CoverageAgainstReference() {
    std::mt19937 rng(773);
    for (int trial = 0; trial < 4096; ++trial) {
        const uint32_t w = 1 + rng() % 15, h = 1 + rng() % 13;
        std::vector<GpuCopyCoverRect> rects(trial % 36);
        for (auto& r : rects) {
            r.X = rng() % (w + 2);
            r.Y = rng() % (h + 2);
            r.Width = rng() % 17;
            r.Height = rng() % 15;
            if (rng() % 16 == 0)
                r.Height = UINT32_MAX;
            if (rng() % 16 == 0)
                r.Width = UINT32_MAX;
        }
        bool full = true;
        for (uint32_t y = 0; y < h; ++y)
            for (uint32_t x = 0; x < w; ++x)
                full &= std::any_of(rects.begin(), rects.end(), [&](const auto& r) {
                    return x >= r.X && y >= r.Y && x - r.X < r.Width && y - r.Y < r.Height;
                });
        Require(GpuCopyRectsCoverExactly(w, h, rects) == full, "coverage differs from texel reference");
    }
}

static void PressureTrim() {
    GpuCopyImagePool<int> pool;
    for (int i = 0; i < 10; ++i)
        pool.Release(Key(2, 2), i, 16, 1);
    Require(pool.Trim(31, 30, 4).empty(), "do not evict a recent entry");
    Require(pool.Trim(32).empty(), "ordinary idle limit still applies");
    Require(pool.Trim(32, 30, 4).size() == 4 && pool.Bytes() == 96, "pace age evictions");
    auto limits = pool.Limits();
    limits.MaxEntries = 1;
    pool.SetLimits(limits);
    Require(pool.Trim(33, 30, 1).size() == 5 && pool.Bytes() == 16, "hard cap takes precedence");
}

// Model two frames in flight. Only the slot whose fence has signalled
// can return an image. Account for every simulated allocation on teardown.
static void LongPoolPressure() {
    GpuCopyImagePoolLimits limits;
    limits.MaxEntries = 6;
    limits.MaxBytes = 128 * 1024;
    GpuCopyImagePool<int> pool(limits);
    struct Slot {
        GpuCopyImagePoolKey key{};
        int id = 0;
    } slots[2];
    int allocated = 0;
    size_t destroyed = 0;
    auto retire = [&](Slot& slot, unsigned frame) {
        if (!slot.id)
            return;
        const auto bytes = 4U * slot.key.Width * slot.key.Height;
        destroyed += pool.Release(slot.key, slot.id, bytes, frame).size();
        slot.id = 0;
    };
    for (unsigned frame = 0; frame < 100000; ++frame) {
        auto& slot = slots[frame % 2];
        retire(slot, frame);
        if (frame % 127 == 0)
            destroyed += pool.Trim(frame, 1, 2).size();
        slot.key = Key(32U * (1U + (frame / 8) % 10), 64U + (frame / 128) % 3 * 64U);
        if (!pool.Acquire(slot.key, slot.id))
            slot.id = ++allocated;
        Require(slot.id != slots[1 - frame % 2].id, "reused an in-flight allocation");
        Require(pool.Entries() <= limits.MaxEntries && pool.Bytes() <= limits.MaxBytes, "pool exceeded budget");
        Require(size_t(allocated) == destroyed + pool.Entries() + (frame ? 2U : 1U), "allocation drift");
    }
    for (auto& slot : slots)
        retire(slot, 100000);
    destroyed += pool.ReleaseAll().size();
    Require(destroyed == size_t(allocated) && !pool.Bytes() && !pool.Entries(), "leak after teardown");
    Require(allocated < 50000 && pool.Stats().Rejected > 0, "expected reuse and oversize rejection");
}

int main() {
    const GpuCaptureVersion original{9, 4, 81, 10, 320, 240, 0};
    Require(original.Matches(original), "identical capture refused");
    struct Surface {
        GpuCaptureVersion CaptureVersion;
        const uint64_t* SharedCapture;
        uint64_t MappedIdentity;
        unsigned Image;
        bool MappedWholeCapture = true, MappedFullLayout = true;
    };
    const uint64_t shared = 17, other = 17;
    const Surface base{ original, &shared, 17, 9 };
    Require(GpuCopySharesWholeMapping(base, base), "shared whole mapping rejected");
    auto alias = base;
    alias.SharedCapture = &other;
    Require(!GpuCopySharesWholeMapping(alias, base), "distinct storage accepted");
    alias = base;
    alias.MappedFullLayout = false;
    Require(!GpuCopySharesWholeMapping(alias, base), "partial layout accepted");
    alias = base;
    ++alias.CaptureVersion.Write;
    Require(!GpuCopySharesWholeMapping(alias, base), "stale write accepted");
    alias = base;
    ++alias.Image;
    Require(!GpuCopySharesWholeMapping(alias, base), "different image accepted");
    Require(!GpuCaptureVersion{}.Matches({}), "unknown version accepted");
    for (auto changed : {GpuCaptureVersion{10,4,81,10,320,240,0}, {9,5,81,10,320,240,0},
                         {9,4,82,10,320,240,0}, {9,4,81,11,320,240,0},
                         {9,4,81,10,640,240,0}, {9,4,81,10,320,240,1}})
        Require(!original.Matches(changed), "stale capture accepted");
    try {
        KeyEquality();
        ReuseOnlyExactKey();
        MostRecentFirst();
        EntryAndByteBounds();
        IdleTrimAndReleaseAll();
        Disabled();
        Coverage();
        CoverageAgainstReference();
        PressureTrim();
        LongPoolPressure();
    } catch (const std::exception&) {
        return 1;
    }
    std::cout << "gpu_copy_image_pool_tests passed" << std::endl;
    return 0;
}
