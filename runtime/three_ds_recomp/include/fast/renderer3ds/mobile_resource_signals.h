#pragma once

#include <atomic>

namespace Fast::Renderer3ds {

// Android callbacks run on the UI thread. Publish only independent scalar
// hints, never pointers to a renderer, queue, Activity or Vulkan device.
class MobileResourceSignals {
  public:
    void SetThermalLimited(bool limited) noexcept {
        mLimited.store(limited, std::memory_order_relaxed);
    }
    bool ThermalLimited() const noexcept {
        return mLimited.load(std::memory_order_relaxed);
    }
    void RequestTrim() noexcept {
        mTrim.store(true, std::memory_order_relaxed);
    }
    bool ConsumeTrim() noexcept {
        return mTrim.exchange(false, std::memory_order_relaxed);
    }

  private:
    std::atomic<bool> mLimited{ false };
    std::atomic<bool> mTrim{ false };
};

inline MobileResourceSignals MobileSignals;

} // namespace Fast::Renderer3ds
