#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/touch.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "test_framework.hpp"

namespace msgs = srf_engine::msgs;
using iphone_srf::Touch;

SRF_TEST(touch_reads_what_it_writes_and_refuses_the_rest) {
  Touch touch;
  touch.points = {{0, 120.0, 300.5}, {3, 0.0, 844.0}};
  const auto again = Touch::from_json(*srf_engine::Json::parse(touch.to_json().dump()));
  CHECK(again && again->points.size() == 2 && again->points[1].id == 3 && again->points[0].y == 300.5 && again->width == 390.0);
  const auto read = [](const std::string& text) { return Touch::from_json(srf_engine::Json::parse(text).value_or(srf_engine::Json())); };
  const auto outside = read(R"({"width":100,"height":200,"points":[{"id":0,"x":-5,"y":900}]})");
  CHECK(outside && outside->points[0].x == 0.0 && outside->points[0].y == 200.0);
  std::string many;
  for (int i = 0; i < 11; ++i) many += std::string(i ? "," : "") + R"({"id":1,"x":1,"y":1})";
  for (const std::string& wrong : {std::string("[]"), std::string("not json"), std::string(R"({"width":0,"height":200,"points":[]})"), std::string(R"({"width":100,"height":200})"),
                                   std::string(R"({"width":100,"height":200,"points":[{"id":0,"x":"5","y":1}]})"), R"({"width":100,"height":200,"points":[)" + many + "]}"})
    CHECK(!read(wrong));
}

namespace {
struct Rig {
  srf_engine::Context context;
  iphone_srf::SensorStreamNode node;
  srf_engine::Node viewer{context, "viewer"};
  std::mutex mutex;
  std::optional<Touch> touch;  // the last one on left/touch
  std::map<std::string, std::string> values;
  srf_engine::Subscription<msgs::String> touches;
  srf_engine::Subscription<msgs::DiagnosticArray> health;

  explicit Rig(bool on)
      : node(context, "left/sensor_stream", {{"prefix", std::string("left")}, {"usbmuxd_socket", std::string("/nowhere")}, {"enable_touch", on}, {"diagnostics_period", 0.1}}) {
    touches = context.topics().subscribe<msgs::String>("left/touch", [this](const msgs::String& m) {
      const std::lock_guard<std::mutex> lock(mutex);
      const auto json = srf_engine::Json::parse(m.data);
      if (json && (*json)["header"]["stamp"].is_number()) touch = Touch::from_json(*json);
    });
    health = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [this](const msgs::DiagnosticArray& m) {
      const std::lock_guard<std::mutex> lock(mutex);
      for (const auto& status : m.status)
        if (status.name == "left")
          for (const auto& entry : status.values) values[entry.key] = entry.value;
    });
  }
  void press(const std::string& who, const std::string& points) {
    viewer.publish("left/touch_input", msgs::String{R"({"source":")" + who + R"(","width":390,"height":844,"points":[)" + points + "]}"});
  }
  template <typename Ready>
  bool wait(const Ready& ready, int ms = 3000) {
    for (int i = 0; i < ms / 5; ++i, std::this_thread::sleep_for(std::chrono::milliseconds(5))) {
      const std::lock_guard<std::mutex> lock(mutex);
      if (ready()) return true;
    }
    return false;
  }
  bool fingers(std::size_t count) { return wait([&] { return touch && touch->points.size() == count; }); }
};
const std::string kFinger = R"({"id":0,"x":120,"y":300})", kOther = R"({"id":1,"x":10,"y":20})";
}  // namespace

SRF_TEST(touch_is_published_all_the_time_and_follows_the_viewer) {
  Rig rig(true);
  CHECK(rig.fingers(0));  // nobody touches, and there is no phone either
  rig.press("a", kFinger + "," + kOther);
  CHECK(rig.fingers(2));
  rig.press("a", "");
  CHECK(rig.fingers(0));
  CHECK(rig.wait([&] { return std::stod(rig.values["touch_rate"].empty() ? "0" : rig.values["touch_rate"]) > 20.0; }));
}

SRF_TEST(touch_ends_when_the_viewer_is_gone) {
  Rig rig(true);
  rig.press("a", kFinger);
  CHECK(rig.fingers(1));
  const auto begin = std::chrono::steady_clock::now();
  CHECK(rig.fingers(0));  // no word any more
  CHECK(std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(1500));
}

SRF_TEST(touch_belongs_to_the_viewer_that_pressed_first) {
  Rig rig(true);
  rig.press("a", kFinger);
  CHECK(rig.fingers(1));
  rig.press("b", kFinger + "," + kOther);
  rig.press("b", "");  // neither moves nor lifts a's finger
  rig.press("a", kFinger);
  CHECK(!rig.wait([&] { return rig.touch->points.size() != 1; }, 200));
  rig.press("a", "");
  CHECK(rig.fingers(0));
  rig.press("b", kFinger + "," + kOther);
  CHECK(rig.fingers(2));
}

SRF_TEST(touch_is_off_by_default_and_counts_what_it_cannot_read) {
  Rig off(false);
  off.press("a", kFinger);
  CHECK(off.wait([&] { return off.values["touch_rate"] == "off"; }));
  CHECK(!off.wait([&] { return off.touch.has_value(); }, 150));
  Rig on(true);
  on.viewer.publish("left/touch_input", msgs::String{"nonsense"});
  CHECK(on.wait([&] { return on.values["bad_messages"] == "1"; }));
}
