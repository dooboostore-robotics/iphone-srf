// SimulatedSensorStream: the real SensorStreamNode reads the simulated phone while the simulation runs at several speeds
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/simulator/simulated_sensor_stream.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/math.hpp"
#include "srf_engine/time/simulated_time_source.hpp"
#include "test_framework.hpp"

namespace msgs = srf_engine::msgs;

namespace {

constexpr double kRamp = 0.05;  // rad/s²: the body turns faster and faster, so the turning speed tells the time of a reading

class Mount final : public srf_simulator::mounts::CameraMount {
 public:
  void set_camera_callback(const void*, std::function<void(double)>) override {}
  [[nodiscard]] msgs::Pose2D base_pose() const override { return {x, 0.0, 0.5 * kRamp * time * time}; }
  [[nodiscard]] std::map<std::string, double> joint_positions() const override { return {}; }
  double time = 0.0;
  double x = 0.0;
};

struct Rig {
  explicit Rig(iphone_srf::simulator::SimulatedSensorStreamOptions options) : phone(options) {
    srf_engine::Context::Options context_options;
    context_options.time_source = clock;
    context = std::make_unique<srf_engine::Context>(context_options);
    phone.attach(&mount);
    subscription = context->topics().subscribe<msgs::Imu>("imu/data", [this](const msgs::Imu& m) {
      std::lock_guard<std::mutex> lock(mutex);
      seen.push_back(m);
    }, srf_engine::QOS_KEEP_ALL);
    start("sensor_stream");
  }
  void start(const std::string& name, bool gps = false) {
    node = std::make_unique<iphone_srf::SensorStreamNode>(*context, name, std::map<std::string, srf_engine::ParamValue>{{"usbmuxd_socket", phone.usbmuxd_socket()}, {"enable_gps", gps}});
  }
  // Runs the simulation from `from` for some seconds, this much faster than real time
  void run(double from, double seconds, double speed) {
    auto next = std::chrono::steady_clock::now();
    for (int i = 0; i <= static_cast<int>(seconds * 100.0 + 0.5); ++i) {
      mount.time = from + 0.01 * i;
      clock->set(mount.time);
      phone.step(mount.time);
      next += std::chrono::microseconds(static_cast<int>(1e4 / speed));
      std::this_thread::sleep_until(next);
    }
  }
  std::vector<msgs::Imu> take() {
    std::lock_guard<std::mutex> lock(mutex);
    return std::exchange(seen, {});
  }

  std::shared_ptr<srf_engine::SimulatedTimeSource> clock = std::make_shared<srf_engine::SimulatedTimeSource>();
  std::unique_ptr<srf_engine::Context> context;
  Mount mount;
  iphone_srf::simulator::SimulatedSensorStream phone;
  std::mutex mutex;
  std::vector<msgs::Imu> seen;  // (mutex)
  srf_engine::Subscription<msgs::Imu> subscription;
  std::unique_ptr<iphone_srf::SensorStreamNode> node;
};

// Stamp of the message minus the time it was measured (s), in order
std::vector<double> late(const std::vector<msgs::Imu>& messages) {
  std::vector<double> out;
  for (const auto& m : messages) out.push_back(m.header.stamp - m.angular_velocity.z / kRamp);
  std::sort(out.begin(), out.end());
  return out;
}

}  // namespace

SRF_TEST(simulated_sensor_stream_keeps_the_time_at_every_simulation_speed) {
  iphone_srf::simulator::SimulatedSensorStreamOptions options;
  options.phone.noisy = false;
  options.phone.clock_ppm = 50.0;
  for (const double speed : {0.3, 1.0, 5.0, 20.0}) {
    Rig rig(options);
    rig.run(0.0, 1.0 * std::max(1.0, speed), speed);  // connects
    (void)rig.take();
    const double from = 1.0 * std::max(1.0, speed) + 0.01, seconds = speed < 1.0 ? 1.0 : 2.0 * speed;
    rig.run(from, seconds, speed);
    const auto errors = late(rig.take());
    CHECK(static_cast<double>(errors.size()) > 0.97 * seconds * options.phone.rate);
    if (errors.empty()) continue;
    std::printf("    speed %4.1f: %5zu messages, stamp late by p50 %.1f p95 %.1f max %.1f ms\n", speed, errors.size(), 1e3 * errors[errors.size() / 2],
                1e3 * errors[errors.size() * 95 / 100], 1e3 * errors.back());
    CHECK(errors.front() > -0.001);
    CHECK(errors[errors.size() * 95 / 100] < (speed > 10.0 ? 0.05 : 0.025));  // delay, one or two simulation steps, and the way through the socket
  }
}

SRF_TEST(simulated_sensor_stream_serves_a_node_that_starts_later) {
  iphone_srf::simulator::SimulatedSensorStreamOptions options;
  options.phone.noisy = false;
  Rig rig(options);
  rig.run(0.0, 5.0, 5.0);
  CHECK(!rig.take().empty());
  rig.node.reset();
  rig.run(5.01, 5.0, 5.0);  // nobody listens
  (void)rig.take();
  rig.start("again");
  rig.run(10.02, 5.0, 5.0);
  const auto errors = late(rig.take());
  CHECK(errors.size() > 3.5 * options.phone.rate);
  if (!errors.empty()) CHECK(errors.front() > -0.001 && errors[errors.size() * 95 / 100] < 0.025);  // nothing old
}

SRF_TEST(simulated_sensor_stream_sends_what_the_app_sends) {
  iphone_srf::simulator::SimulatedSensorStreamOptions options;
  options.phone.rpy = {0.5 * M_PI, 0.0, 0.0};  // the screen looks to the robot's right, its top points up
  Rig rig(options);
  std::vector<msgs::Imu> truths;
  rig.phone.set_truth_callback([&](const msgs::Imu& m) { truths.push_back(m); });
  rig.run(0.0, 3.0, 2.0);
  const auto messages = rig.take();
  CHECK(!messages.empty() && !truths.empty());
  if (messages.empty() || truths.empty()) return;
  const auto& m = messages.back();
  CHECK_NEAR(kRamp * 3.0, m.angular_velocity.y, 0.02);  // the robot's up = the phone's y
  CHECK_NEAR(9.80665, m.linear_acceleration.y, 0.3);
  CHECK_NEAR(9.80665, truths.back().linear_acceleration.y, 1e-3);
  // The orientation tells which way is up, whatever its heading
  const auto up = srf_engine::math::rotate(srf_engine::math::conjugate(m.orientation), {0.0, 0.0, 1.0});
  CHECK_NEAR(1.0, up.y, 1e-6);
}

SRF_TEST(simulated_sensor_stream_sends_fixes_where_the_robot_is) {
  iphone_srf::simulator::SimulatedSensorStreamOptions options;
  options.phone.noisy = false;
  Rig rig(options);
  rig.mount.x = 111.32;  // m east = 0.001° at the equator
  rig.start("with_gps", true);
  std::mutex mutex;
  std::vector<msgs::NavSatFix> fixes;
  const auto subscription = rig.context->topics().subscribe<msgs::NavSatFix>("gps/fix", [&](const msgs::NavSatFix& m) {
    std::lock_guard<std::mutex> lock(mutex);
    fixes.push_back(m);
  });
  rig.run(0.0, 8.0, 2.0);
  std::lock_guard<std::mutex> lock(mutex);
  CHECK(fixes.size() >= 5 && fixes.size() <= 9);
  if (fixes.empty()) return;
  CHECK_NEAR(options.gps_origin[0], fixes.back().latitude, 1e-9);
  CHECK_NEAR(options.gps_origin[1] + 0.001 / std::cos(options.gps_origin[0] * M_PI / 180.0), fixes.back().longitude, 1e-8);
  CHECK_NEAR(options.gps_error * options.gps_error, fixes.back().position_covariance[0], 0.01);
  CHECK(std::abs(fixes.back().header.stamp - rig.mount.time) < 1.5);
}
