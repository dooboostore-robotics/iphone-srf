#include "iphone_srf/sim/simulated_sensor_stream.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <utility>

#include "iphone_srf/sim/sensor_stream_messages.hpp"
#include "srf_engine/math.hpp"
#include "srf_simulator/runner.hpp"

namespace iphone_srf::sim {

namespace msgs = srf_engine::msgs;

SimulatedSensorStream::SimulatedSensorStream(SimulatedSensorStreamOptions options)
    : srf_simulator::SimPlugin({"iphone_srf.sensor_stream", "iPhone (sim)", "1.0", {"CameraMount"}}),
      options_(options),
      imu_(options.phone),
      usbmuxd_([this](const FakeUsbmuxd::Connection& connection, int) { talk(connection); }) {
  std::mt19937 random(options_.phone.seed);
  heading_ = srf_engine::math::from_yaw(options_.phone.noisy ? std::uniform_real_distribution<double>(-M_PI, M_PI)(random) : 0.0);
}

void SimulatedSensorStream::initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) {
  attach(robot.mount<srf_simulator::mounts::CameraMount>());
  if (mount_ == nullptr) std::fprintf(stderr, "[iphone_srf::sim] the robot has no CameraMount - the phone sends nothing\n");
  host.runner().add_listener([this](srf_simulator::World& world) { step(world.time()); });
}

void SimulatedSensorStream::step(double time) {
  if (mount_ == nullptr) return;
  std::string out;
  for (const auto& r : imu_.step(time, *mount_)) {
    const auto acceleration = [this](const auto& v) {
      const double g = options_.gravity ? 1.0 : 0.0;
      return msgs::Vector3{v.acceleration.x + g * v.gravity.x, v.acceleration.y + g * v.gravity.y, v.acceleration.z + g * v.gravity.z};
    };
    const auto a = acceleration(r.measured);
    const auto& w = r.measured.angular_velocity;
    const auto q = srf_engine::math::multiply(heading_, r.measured.orientation);
    out += sensor_stream::frame(sensor_stream::imu(static_cast<std::uint64_t>(std::llround(r.phone_time * 1e9)), {a.x, a.y, a.z}, {w.x, w.y, w.z}, {q.x, q.y, q.z, q.w}));
    if (!truth_) continue;
    msgs::Imu truth;
    truth.header.stamp = r.time;
    truth.angular_velocity = r.truth.angular_velocity;
    truth.linear_acceleration = acceleration(r.truth);
    truth.orientation = r.truth.orientation;
    truth_(truth);
  }
  if (out.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_) return;  // nobody listens: the app drops it
    outbox_ += out;
  }
  news_.notify_one();
}

void SimulatedSensorStream::talk(const FakeUsbmuxd::Connection& connection) {
  std::unique_lock<std::mutex> lock(mutex_);
  connected_ = true;
  outbox_.clear();
  auto beat = std::chrono::steady_clock::now();
  while (!connection.done()) {
    news_.wait_for(lock, std::chrono::milliseconds(50), [this] { return !outbox_.empty(); });
    std::string out = std::exchange(outbox_, {});
    lock.unlock();
    if (const auto now = std::chrono::steady_clock::now(); now - beat > std::chrono::seconds(1)) {  // also while the simulation is paused
      out += sensor_stream::heartbeat();
      beat = now;
    }
    const bool gone = !connection.send(out);
    lock.lock();
    if (gone) break;
  }
  connected_ = false;
}

}  // namespace iphone_srf::sim
