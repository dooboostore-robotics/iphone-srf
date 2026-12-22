// Iphone 화면 시험: 진짜 diagnostics 토픽 → 화면 글, 다른 이름 항목은 무시
#include <chrono>
#include <thread>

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

  drive.press("u");  // 탭 글자 = 바로 그 탭
  CHECK(drive.shows("메인 › iPhone"));
  CHECK(drive.shows("iPhone: 데이터 없음"));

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
  CHECK(drive.shows("초당 횟수    IMU 99.8 · 깊이 30.0 Hz"));
  CHECK(drive.shows("도는 빠르기  31.5 °/s"));
  CHECK(drive.shows("가속도       9.810 m/s²"));
  CHECK(drive.shows("깨진 메시지  2"));
  CHECK(drive.shows("값 나이      0.010 s · 연결 true"));
  CHECK(drive.shows("SHOULD_NOT_SHOW") == false);
}

SRF_TEST(iphone_screen_switches_a_topic_through_the_node_parameter) {
  srf_engine::Context context;
  srf_engine::Node phone(context, "sensor_stream", {{"node_diagnostics_period", 0.0}});
  const auto depth = phone.declare_parameter<bool>("enable_depth", false);
  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<iphone_srf::viz::IphoneTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 120, 30);
  drive.press("u");
  CHECK(drive.shows("깊이 — ○ 꺼짐"));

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
  press_until("off", "깊이 — ○ 꺼짐", true);
  press_until("30.0", "깊이 — ● 켜짐", false);
}
