#include "touch_area.hpp"

#include <cmath>
#include <optional>
#include <utility>

namespace iphone_srf {

bool TouchArea::press(const std::string& text, double now) {
  const auto json = srf_engine::Json::parse(text);
  if (!json) return false;
  auto touch = Touch::from_json(*json);
  if (!touch) return false;
  const std::string source = (*json)["source"].as_string();
  if (!at(now).points.empty() && source != source_) return true;  // somebody else has it
  touch_ = std::move(*touch);
  source_ = source;
  heard_ = now;
  return true;
}

void TouchArea::release() { touch_.points.clear(); }

const Touch& TouchArea::at(double now) {
  if (std::abs(now - heard_) > kSilence) release();  // abs: a recording that is played again goes back in time
  return touch_;
}

}  // namespace iphone_srf
