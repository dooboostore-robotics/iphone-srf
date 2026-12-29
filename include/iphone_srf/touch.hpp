#pragma once
// The screen of a phone, pressed in a viewer: the app itself cannot send touches. JSON in a std_msgs/String, the same shape in both directions:
//   {"header": {"stamp": 12.5}, "width": 390, "height": 844, "points": [{"id": 0, "x": 120, "y": 300}]}
// Viewer → <prefix>/touch_input: "source" (which viewer) instead of the header. Node → <prefix>/touch: again and again, points [] = nobody touches.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "srf_engine/util/json.hpp"

namespace iphone_srf {

struct TouchPoint {
  std::int64_t id = 0;  // the same as long as the finger stays down
  double x = 0.0;       // 0 (left) … width
  double y = 0.0;       // 0 (top) … height
};

struct Touch {
  static constexpr std::size_t kMaxPoints = 10;  // fingers

  double width = 390.0;  // size of the area that x and y lie in
  double height = 844.0;
  std::vector<TouchPoint> points;

  // nullopt = not a touch. Positions outside of the area are moved to its edge
  [[nodiscard]] static std::optional<Touch> from_json(const srf_engine::Json& json) {
    const auto number = [](const srf_engine::Json& value) { return value.is_number() && std::isfinite(value.as_double()); };
    Touch touch;
    if (!number(json["width"]) || !number(json["height"]) || !json["points"].is_array() || json["points"].as_array().size() > kMaxPoints) return std::nullopt;
    touch.width = json["width"].as_double();
    touch.height = json["height"].as_double();
    if (touch.width <= 0.0 || touch.height <= 0.0) return std::nullopt;
    for (const auto& point : json["points"].as_array()) {
      if (!number(point["id"]) || std::abs(point["id"].as_double()) > 1e15 || !number(point["x"]) || !number(point["y"])) return std::nullopt;
      touch.points.push_back({point["id"].as_int(), std::clamp(point["x"].as_double(), 0.0, touch.width), std::clamp(point["y"].as_double(), 0.0, touch.height)});
    }
    return touch;
  }
  [[nodiscard]] srf_engine::Json to_json() const {
    auto json = srf_engine::Json::object(), list = srf_engine::Json::array();
    for (const auto& point : points) {
      auto item = srf_engine::Json::object();
      item["id"] = point.id;
      item["x"] = point.x;
      item["y"] = point.y;
      list.push(std::move(item));
    }
    json["width"] = width;
    json["height"] = height;
    json["points"] = std::move(list);
    return json;
  }
};

}  // namespace iphone_srf
