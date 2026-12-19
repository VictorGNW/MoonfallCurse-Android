#pragma once

#include "fast/renderer3ds/mobile_resource_signals.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <span>
#include <string_view>
#include <system_error>
#include <thread>
#ifdef __ANDROID__
#include <pthread.h>
#include <sched.h>
#endif

namespace Oot3dNativeGame {

// Two owners already run independently: guest and presentation. Reserve their
// capacity before lending any spare cores to work on immutable draw snapshots.
inline unsigned VisualHelperBudget(std::span<unsigned> capacities) {
    if (capacities.size() <= 2 || std::find(capacities.begin(), capacities.end(), 0U) != capacities.end())
        return 0;
    std::sort(capacities.begin(), capacities.end());
    // Include both big and prime cores above the first cluster gap. A flat
    // topology has no evidence of a slower cluster.
    size_t fast = capacities.size();
    for (size_t i = 1; i < capacities.size(); ++i) {
        if (uint64_t(capacities[i]) * 100 >= uint64_t(capacities[i - 1]) * 115) {
            fast = capacities.size() - i;
            break;
        }
    }
    return fast >= 4 ? 2 : fast == 3 ? 1 : 0;
}

inline unsigned DetectVisualHelpers(bool& automatic) {
    const char* overrideCount = std::getenv("TRIAEVUM_VISUAL_WORKERS");
    const bool manual = overrideCount && overrideCount[0] >= '0' && overrideCount[0] <= '2' &&
                        overrideCount[1] == '\0';
    automatic = !manual;
    const unsigned requested = manual ? unsigned(overrideCount[0] - '0') : 0U;
#ifdef __ANDROID__
    cpu_set_t allowed{};
    if (sched_getaffinity(0, sizeof(allowed), &allowed) != 0) return requested;
    const int count = CPU_COUNT(&allowed);
    if (count <= 2) return 0;
    if (manual) return std::min(requested, unsigned(count - 2));
    std::array<unsigned, CPU_SETSIZE> values{};
    for (const auto* metric : {"cpu_capacity", "cpufreq/cpuinfo_max_freq"}) {
        size_t used = 0;
        for (int cpu = 0; cpu < CPU_SETSIZE; ++cpu) {
            if (!CPU_ISSET(cpu, &allowed)) continue;
            char path[128];
            std::snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/%s", cpu, metric);
            auto* file = std::fopen(path, "r");
            if (!file) break;
            unsigned value = 0;
            const int read = std::fscanf(file, "%u", &value);
            std::fclose(file);
            if (read != 1 || !value) break;
            values[used++] = value;
        }
        if (used == size_t(count)) {
            auto available = std::span(values).first(used);
            // Some kernels report a constant capacity even for mixed cores.
            // Prefer frequency evidence before treating them as homogeneous.
            if (std::string_view(metric) == "cpu_capacity" &&
                std::all_of(available.begin(), available.end(), [&](unsigned v) { return v == values[0]; }))
                continue;
            const auto helpers = VisualHelperBudget(available);
            std::fprintf(stderr, "TRIAEVUM_VISUAL_CPU allowed=%d metric=%s helpers=%u\n", count, metric, helpers);
            return helpers;
        }
    }
    std::fprintf(stderr, "TRIAEVUM_VISUAL_CPU allowed=%d metric=unknown helpers=0\n", count);
#endif
    return requested;
}

// One bounded pool per session. The guest never waits behind a rendering
// batch (or vice versa). The caller works too, and can finish the entire
// batch before a sleeping helper wakes. Only helpers that joined must drain.
class VisualDrawWorkers final {
  public:
    static constexpr size_t Lanes = 3;
    static constexpr size_t MinimumDraws = 128;

    explicit VisualDrawWorkers(unsigned requested, bool automatic = false) : mAutomatic(automatic) {
        for (unsigned i = 0; i < std::min(requested, 2U); ++i) {
            try {
                mThreads[i] = std::thread([this, i] { Worker(i + 1); });
                ++mCount;
            } catch (const std::system_error&) {
                break;
            }
        }
    }
    ~VisualDrawWorkers() {
        {
            std::lock_guard lock(mMutex);
            mStop = true;
        }
        mWake.notify_all();
        for (auto& thread : mThreads) if (thread.joinable()) thread.join();
        std::fprintf(stderr, "TRIAEVUM_VISUAL_WORKERS helpers=%u batches=%llu helper_draws=%llu caller_draws=%llu "
                             "thermal_batches=%llu busy_batches=%llu caller_only_batches=%llu\n",
                     mCount, static_cast<unsigned long long>(mBatches),
                     static_cast<unsigned long long>(mDraws[1] + mDraws[2]),
                     static_cast<unsigned long long>(mDraws[0]), static_cast<unsigned long long>(mThermalBatches),
                     static_cast<unsigned long long>(mBusyBatches.load(std::memory_order_relaxed)),
                     static_cast<unsigned long long>(mCallerOnlyBatches));
    }
    unsigned Count() const { return mCount; }
    unsigned HelperLimit() const {
        // Keep both threads alive. Recovery applies to the next batch and
        // never interrupts an active lane or changes manual comparisons.
        return mAutomatic && mCount > 1 && Fast::Renderer3ds::MobileSignals.ThermalLimited() ? 1U : mCount;
    }

    template<class Function>
    static void For(VisualDrawWorkers* pool, size_t size, Function&& fn) {
        if (!pool || !pool->mCount || size < MinimumDraws) {
            fn(0, 0, size);
            return;
        }
        std::unique_lock owner(pool->mOwner, std::try_to_lock);
        if (!owner) {
            pool->mBusyBatches.fetch_add(1, std::memory_order_relaxed);
            fn(0, 0, size);
            return;
        }
        // Stack storage is borrowed only until every participating lane exits.
        const unsigned limit = pool->HelperLimit();
        auto invoke = [&](size_t lane, size_t begin, size_t end) { fn(lane, begin, end); };
        {
            std::lock_guard lock(pool->mMutex);
            pool->mNext.store(0, std::memory_order_relaxed);
            pool->mSize = size;
            pool->mFailure = {};
            pool->mContext = &invoke;
            pool->mAccepting = true;
            pool->mSlots = limit;
            if (limit < pool->mCount) ++pool->mThermalBatches;
            pool->mInvoke = [](void* context, size_t lane, size_t begin, size_t end) {
                (*static_cast<decltype(invoke)*>(context))(lane, begin, end);
            };
            ++pool->mBatches;
        }
        if (limit == 1) pool->mWake.notify_one();
        else pool->mWake.notify_all();
        pool->Consume(0);
        std::unique_lock lock(pool->mMutex);
        pool->mAccepting = false;
        pool->mDone.wait(lock, [&] { return pool->mActive == 0; });
        if (pool->mSlots == limit) ++pool->mCallerOnlyBatches;
        pool->mContext = nullptr;
        if (pool->mFailure) std::rethrow_exception(pool->mFailure);
    }

  private:
    void Consume(size_t lane) {
      // Reduce atomic claims on large scenes while retaining at least
      // sixteen work units per lane. Small lists keep the previous granularity.
      const size_t chunk = mSize >= 3072 ? 64 : mSize >= 1536 ? 32 : 16;
      size_t draws = 0;
      try {
        for (;;) {
          const auto begin = mNext.fetch_add(chunk, std::memory_order_relaxed);
          if (begin >= mSize)
            break;
          const auto end = std::min(begin + chunk, mSize);
          mInvoke(mContext, lane, begin, end);
          draws += end - begin;
        }
      } catch (...) {
        mNext.store(mSize, std::memory_order_relaxed);
        std::lock_guard lock(mMutex);
        if (!mFailure)
          mFailure = std::current_exception();
      }
        mDraws[lane] += draws;
    }
    void Worker(size_t lane) {
#ifdef __ANDROID__
        pthread_setname_np(pthread_self(), "PicaVisual");
#endif
        uint64_t seen = 0;
        std::unique_lock lock(mMutex);
        for (;;) {
            mWake.wait(lock, [&] {
                return mStop || (mAccepting && mSlots && seen != mBatches &&
                                 mNext.load(std::memory_order_relaxed) < mSize);
            });
            if (mStop) return;
            seen = mBatches;
            --mSlots;
            ++mActive;
            lock.unlock();
            Consume(lane);
            lock.lock();
            if (--mActive == 0) mDone.notify_one();
        }
    }

    std::array<std::thread, Lanes - 1> mThreads;
    std::mutex mOwner, mMutex;
    std::condition_variable mWake, mDone;
    bool mStop = false, mAccepting = false;
    const bool mAutomatic;
    unsigned mCount = 0, mActive = 0, mSlots = 0;
    uint64_t mThermalBatches = 0, mCallerOnlyBatches = 0;
    std::atomic<uint64_t> mBusyBatches{0};
    uint64_t mBatches = 0;
    std::array<uint64_t, Lanes> mDraws{};
    std::exception_ptr mFailure;
    size_t mSize = 0;
    void* mContext = nullptr;
    void (*mInvoke)(void*, size_t, size_t, size_t) = nullptr;
    // Do not invalidate the immutable invocation context with each claim.
    alignas(64) std::atomic<size_t> mNext{0};
};

} // namespace Oot3dNativeGame
