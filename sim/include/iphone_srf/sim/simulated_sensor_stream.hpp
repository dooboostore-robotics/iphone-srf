#pragma once
// A simulated iPhone that runs the SensorStream app, fixed to a robot of srf-simulator. It has no node of its own: the real
// SensorStreamNode connects to it through a fake usbmuxd, so protocol, clock and reconnects are the real ones.
//   sim::SimulatedSensorStream phone;           // must outlive the Simulator
//   simulator.add_plugin(phone);                // or attach(): needs the robot's CameraMount (its true pose)
//   SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", phone.usbmuxd_socket()}});
// IMU, and a GPS fix each second. Noise, clock, delay and where it sits: options.phone (srf-simulator's sensors/phone_imu.hpp).
#include <array>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <random>
#include <string>

#include "iphone_srf/sim/fake_usbmuxd.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_simulator/mounts/camera_mount.hpp"
#include "srf_simulator/sensors/phone_imu.hpp"
#include "srf_simulator/sim_plugin.hpp"

namespace iphone_srf::sim {

struct SimulatedSensorStreamOptions {
  srf_simulator::sensors::PhoneImuOptions phone;
  // Whether the acceleration includes gravity is not known (README "What is known and what is assumed"). Left out by
  // default: the only hint is a review in the App Store that asks for a way to include it.
  bool gravity = false;
  // Where the simulation's origin lies: latitude, longitude (degrees), altitude (m). x is east, y north. Not a real place of anybody
  std::array<double, 3> gps_origin{45.0, 10.0, 100.0};
  double gps_error = 3.0;  // m: σ of the error, which wanders within about a minute (assumed: open sky). Twice as much upwards
};

class SimulatedSensorStream final : public srf_simulator::SimPlugin {
 public:
  explicit SimulatedSensorStream(SimulatedSensorStreamOptions options = {});

  void initialize(srf_simulator::SimHost& host, srf_simulator::RobotSlot& robot) override;
  void shutdown() override { attach(nullptr); }
  void attach(srf_simulator::mounts::CameraMount* mount) { mount_ = mount; }  // before the simulation runs
  void step(double time);                                                    // each simulation step (initialize() sees to it)

  [[nodiscard]] const std::string& usbmuxd_socket() const { return usbmuxd_.path; }
  // What a perfect sensor would have sent, at its true time on the simulation clock (simulation thread)
  void set_truth_callback(std::function<void(const srf_engine::msgs::Imu&)> callback) { truth_ = std::move(callback); }

 private:
  void talk(const FakeUsbmuxd::Connection& connection);  // the fake's thread
  [[nodiscard]] std::string fix(double phone_time);

  SimulatedSensorStreamOptions options_;
  srf_simulator::sensors::PhoneImu imu_;
  srf_simulator::mounts::CameraMount* mount_ = nullptr;
  srf_engine::msgs::Quaternion heading_;  // the app's orientation starts from an arbitrary heading
  std::function<void(const srf_engine::msgs::Imu&)> truth_;
  std::mt19937 gps_random_;
  std::array<double, 3> gps_error_{};  // m, now: east, north, up
  double gps_next_ = 0.0;              // s, the phone's clock
  std::mutex mutex_;
  std::condition_variable news_;
  bool connected_ = false;  // (mutex_)
  std::string outbox_;      // (mutex_)
  FakeUsbmuxd usbmuxd_;     // last: its thread uses the rest
};

}  // namespace iphone_srf::sim
