#pragma once

#include <algorithm>
#include <chrono>

namespace Oot3dNativeGame {

// The final spin compensates for late wakeups after sleep_until. Keep the
// largest observed delay across the current and preceding 16 sleeps. A bad
// wakeup widens the margin immediately, a reduction needs a full block.
class AndroidWakeMargin {
public:
  using Duration = std::chrono::nanoseconds;
  static constexpr Duration Maximum = std::chrono::microseconds(500);

  void Record(Duration delay) noexcept {
    current = std::clamp(delay, current, Maximum);
    if (++samples == 16) {
      previous = current;
      current = Duration::zero();
      samples = 0;
    }
  }

  Duration Budget(bool adaptive) const noexcept {
    using namespace std::chrono_literals;
    if (!adaptive)
      return Maximum;
    return std::clamp(std::max(previous, current) + 50us, Duration(100us),
                      Maximum);
  }

private:
  Duration previous = Maximum;
  Duration current{};
  unsigned samples = 0;
};

} // namespace Oot3dNativeGame
