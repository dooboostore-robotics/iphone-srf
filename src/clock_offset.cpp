#include "iphone_srf/clock_offset.hpp"

#include <algorithm>
#include <cmath>

namespace iphone_srf {

double ClockOffset::to_local(double phone_stamp, double now, bool small) {
  constexpr double kDrift = 1e-4;  // s per s
  constexpr double kJump = 1.0;    // s
  constexpr double kQuiet = 1.0;   // s
  const double seen = now - phone_stamp;
  const bool steady = offset_ && std::abs(seen - *offset_) < kJump;
  if (small) small_at_ = now;
  if (!small && small_at_ && now - *small_at_ < kQuiet) return steady ? phone_stamp + *offset_ : now;
  offset_ = steady ? std::min(seen, *offset_ + kDrift * std::max(0.0, phone_stamp - last_)) : seen;
  last_ = phone_stamp;
  return phone_stamp + *offset_;
}

}  // namespace iphone_srf
