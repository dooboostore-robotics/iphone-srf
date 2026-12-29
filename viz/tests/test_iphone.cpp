// Iphone 화면 시험: 진짜 diagnostics 토픽 → 화면 글, 다른 이름 항목은 무시
#include <chrono>
#include <stdexcept>
#include <thread>

#include "core/iphone_report.hpp"
#include "tui/iphone_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

SRF_TEST(iphone_screen_shows_device_values) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<iphone_srf::viz::IphoneTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);

  drive.press("y");  // 탭 글자 = 바로 그 탭
  CHECK(drive.shows("Main › iPhone"));
  CHECK(drive.shows("iPhone: no data"));

  msgs::DiagnosticArray array;
  msgs::DiagnosticStatus other;  // 다른 장치 — 보이면 안 된다
  other.name = "Other";
  other.message = "SHOULD_NOT_SHOW";
  msgs::DiagnosticStatus status;
  status.name = "iPhone";
  status.level = 1;
  status.message = "warming up";
  status.values = {{"connected", "true"}, {"imu_rate", "99.8"}, {"depth_rate", "30.0"}, {"bad_messages", "2"}, {"sample_age", "0.010"}, {"angular_speed", "31.5"}, {"acceleration", "9.810"}};
  array.status = {other, status};
  for (int i = 0; i < 100 && !drive.shows("warming up"); ++i) {
    robot.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
    std::this_thread::sleep_for(10ms);
    drive.draw();
  }
  CHECK(drive.shows("iPhone  warming up"));
  CHECK(drive.shows("per second   IMU 99.8 · depth 30.0 Hz"));
  CHECK(drive.shows("turning      31.5 °/s"));
  CHECK(drive.shows("acceleration 9.810 m/s²"));
  CHECK(drive.shows("bad messages 2"));
  CHECK(drive.shows("sample age   0.010 s · connected true"));
  CHECK(drive.shows("SHOULD_NOT_SHOW") == false);
}

SRF_TEST(iphone_screen_switches_a_topic_through_the_node_parameter) {
  srf_engine::Context context;
  srf_engine::Node phone(context, "sensor_stream", {{"node_diagnostics_period", 0.0}});
  const auto depth = phone.declare_parameter<bool>("enable_depth", false);
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<iphone_srf::viz::IphoneTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);
  drive.press("y");
  CHECK(drive.shows("depth: ○ off"));

  msgs::DiagnosticArray array;
  array.status.resize(1);
  array.status[0].name = "iPhone";
  const auto press_until = [&](const char* rate, const char* shown, bool expected) {
    array.status[0].values = {{"depth_rate", rate}};
    for (int i = 0; i < 100 && !drive.shows(shown); ++i) {
      phone.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
      std::this_thread::sleep_for(10ms);
      drive.draw();
    }
    CHECK(drive.shows(shown));
    drive.press("3").press("enter");
    for (int i = 0; i < 100 && depth.value() != expected; ++i) std::this_thread::sleep_for(10ms);
    CHECK(depth.value() == expected);
    for (int i = 0; i < 20; ++i) std::this_thread::sleep_for(5ms), drive.draw();  // 처리 중 창이 닫힌다
  };
  press_until("off", "depth: ○ off", true);
  press_until("30.0", "depth: ● on", false);
}

SRF_TEST(iphone_tab_says_why_there_is_nothing_to_see) {
  using iphone_srf::viz::trouble;
  const auto has = [](const std::string& text, const char* what) { return text.find(what) != std::string::npos; };
  CHECK(has(trouble(std::nullopt, "iPhone", "sensor_stream"), "sensor_stream runs on the chosen app"));
  msgs::DiagnosticStatus status;
  status.level = 2;
  status.message = "plug it in";
  status.values = {{"connected", "false"}};
  CHECK(has(trouble(status, "iPhone", "sensor_stream"), "is not connected: plug it in"));
  status.values = {{"connected", "true"}, {"imu_rate", "off"}};
  CHECK(has(trouble(status, "iPhone", "sensor_stream"), "with the imu button"));
  status.values[1].value = "0.0";
  CHECK(has(trouble(status, "iPhone", "sensor_stream"), "plug it in"));  // the node's own words
  status.values[1].value = "99.8";
  CHECK(trouble(status, "iPhone", "sensor_stream").empty());
}

SRF_TEST(iphone_screen_keeps_two_phones_apart) {
  srf_engine::Context context;
  srf_engine::Node left(context, "left/sensor_stream", {{"node_diagnostics_period", 0.0}}), right(context, "right/sensor_stream", {{"node_diagnostics_period", 0.0}});
  const auto left_depth = left.declare_parameter<bool>("enable_depth", false), right_depth = right.declare_parameter<bool>("enable_depth", false);
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<iphone_srf::viz::IphoneTuiPlugin>(iphone_srf::viz::Iphones{{.prefix = "left"}, {.prefix = "right"}}));
  srf_viz::tui::TuiDriver drive(app, 120, 40);
  drive.press("y");
  msgs::DiagnosticArray array;
  array.status.resize(2);
  array.status[0].name = "left", array.status[0].message = "left is fine", array.status[0].values = {{"depth_rate", "off"}};
  array.status[1].name = "right", array.status[1].message = "right waits", array.status[1].values = {{"depth_rate", "off"}};
  for (int i = 0; i < 100 && !(drive.shows("left is fine") && drive.shows("right waits")); ++i) {
    left.publish(srf_engine::DIAGNOSTICS_TOPIC_NAME, array);
    std::this_thread::sleep_for(10ms);
    drive.draw();
  }
  CHECK(drive.shows("left is fine") && drive.shows("right waits"));  // both at a glance
  drive.press("2").press("enter");  // the second phone's own page
  CHECK(drive.shows("right waits") && !drive.shows("left is fine"));
  drive.press("3").press("enter");  // its depth switch
  for (int i = 0; i < 100 && !right_depth.value(); ++i) std::this_thread::sleep_for(10ms);
  CHECK(right_depth.value() && !left_depth.value());
}

SRF_TEST(iphone_plugin_wants_a_prefix_for_each_phone) {
  using iphone_srf::viz::Iphones;
  CHECK(iphone_srf::viz::checked({{}}).size() == 1);  // the default: one phone with the plain names
  CHECK(Iphones({{}})[0].topic("imu/data") == "imu/data" && Iphones({{.prefix = "left"}})[0].topic("imu/data") == "left/imu/data");
  for (const Iphones& wrong : {Iphones{}, Iphones{{.prefix = "left"}, {.prefix = "left"}}, Iphones(2)}) {
    bool refused = false;
    try {
      (void)iphone_srf::viz::checked(wrong);
    } catch (const std::invalid_argument&) {
      refused = true;
    }
    CHECK(refused);
  }
}
