#pragma once

#include <optional>

namespace iphone_srf {

// Maps the phone's clock onto this computer's (s): transfer only ever adds delay, so the message that came fastest tells the
// offset. The offset may creep up by 0.1 ms per second (clock drift); only a clock that went back by more than 1 s starts over.
// A message that is late, by however much, keeps its old time.
// One phone = one clock: small messages (IMU) set the offset. Large ones (images) take longer on the cable and only use it,
// unless no small one came for a second (the IMU is off).
class ClockOffset {
 public:
  [[nodiscard]] double to_local(double phone_stamp, double now, bool small);

 private:
  std::optional<double> offset_;
  std::optional<double> small_at_;  // local time
  double last_ = 0.0;               // phone time of the last message that set the offset
};

}  // namespace iphone_srf
