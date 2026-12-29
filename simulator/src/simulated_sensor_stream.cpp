#include "iphone_srf/simulator/simulated_sensor_stream.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <utility>

#include "iphone_srf/simulator/sensor_stream_messages.hpp"
#include "srf_engine/math.hpp"
#include "srf_simulator/runner.hpp"

namespace iphone_srf::simulator {

namespace msgs = srf_engine::msgs;

SimulatedSensorStream::SimulatedSensorStream(SimulatedSensorStreamOptions options)
    : srf_simulator::SimPlugin({"iphone_srf.sensor_stream", "iPhone (sim)", "1.0", {"CameraMount"}}),
      options_(options),
      imu_(options.phone),
      usbmuxd_([this](const FakeUsbmuxd::Connection& connection, int) { talk(connection); }) {
  gps_random_.seed(options_.phone.seed + 1);
  std::mt19937 random(options_.phone.seed);
  heading_ = srf_engine::math::from_yaw(options_.phone.noisy ? std::uniform_real_distribution<double>(-M_PI, M_PI)(random) : 0.0);
}

void SimulatedSensorStream::initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) {
  attach(robot.mount<srf_simulator::mounts::CameraMount>());
  if (mount_ == nullptr) std::fprintf(stderr, "[iphone_srf::simulator] the robot has no CameraMount - the phone sends nothing\n");
  host.runner().add_listener([this](srf_simulator::World& world) { step(world.time()); });
}

void SimulatedSensorStream::step(double time) {
  if (mount_ == nullptr) return;
  std::string out;
  for (const auto& r : imu_.step(time, *mount_)) {
    constexpr double kG = -9.80665;  // the app sends g, with the opposite sign and without gravity
    const auto& a = r.measured.acceleration;
    const auto& w = r.measured.angular_velocity;
    const auto q = srf_engine::math::multiply(heading_, r.measured.orientation);
    out += sensor_stream::frame(sensor_stream::imu(static_cast<std::uint64_t>(std::llround(r.phone_time * 1e9)), {a.x / kG, a.y / kG, a.z / kG}, {w.x, w.y, w.z}, {q.x, q.y, q.z, q.w}));
    if (r.phone_time >= gps_next_) {
      gps_next_ = std::floor(r.phone_time) + 1.0;
      out += fix(r.phone_time);
    }
    if (!truth_) continue;
    msgs::Imu truth;
    truth.header.stamp = r.time;
    truth.angular_velocity = r.truth.angular_velocity;
    const auto &moving = r.truth.acceleration, &gravity = r.truth.gravity;
    truth.linear_acceleration = {moving.x + gravity.x, moving.y + gravity.y, moving.z + gravity.z};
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

std::string SimulatedSensorStream::fix(double phone_time) {
  constexpr double kMetersPerDegree = 111'320.0;
  constexpr double kKeep = 0.98;  // of the error, each second
  std::normal_distribution<double> normal(0.0, options_.phone.noisy ? 1.0 : 0.0);
  const std::array<double, 3> sigma{options_.gps_error, options_.gps_error, 2.0 * options_.gps_error};
  for (std::size_t i = 0; i < sigma.size(); ++i) gps_error_[i] = kKeep * gps_error_[i] + std::sqrt(1.0 - kKeep * kKeep) * sigma[i] * normal(gps_random_);
  const auto body = mount_->base_pose();
  const auto& origin = options_.gps_origin;
  const std::array<double, 3> place{origin[0] + (body.y + gps_error_[1]) / kMetersPerDegree,
                                    origin[1] + (body.x + gps_error_[0]) / (kMetersPerDegree * std::cos(origin[0] * M_PI / 180.0)),
                                    origin[2] + mount_->base_height() + gps_error_[2]};
  return sensor_stream::frame(sensor_stream::gps(static_cast<std::uint64_t>(std::llround(phone_time * 1e9)), place, {sigma[0], sigma[2]}));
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

}  // namespace iphone_srf::simulator
