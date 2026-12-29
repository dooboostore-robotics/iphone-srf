#pragma once
#include <string>

#include "iphone_srf/touch.hpp"

namespace iphone_srf {

// Who presses the phone's screen, and where. One viewer at a time: the one that pressed first has it until it lets go, or says nothing for kSilence
// (it was closed or cut off while pressing). Not locked.
class TouchArea {
 public:
  static constexpr double kSilence = 0.5;  // s. Viewers repeat what is pressed every 0.1 s

  bool press(const std::string& text, double now);  // a viewer's message; false = not a touch
  void release();
  [[nodiscard]] const Touch& at(double now);  // the state now

 private:
  Touch touch_;
  std::string source_;  // the viewer that has it
  double heard_ = 0.0;  // its last message
};

}  // namespace iphone_srf
