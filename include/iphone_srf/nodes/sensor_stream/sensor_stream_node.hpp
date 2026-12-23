#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "iphone_srf/clock_offset.hpp"
#include "iphone_srf/nodes/sensor_stream/sensor_stream_protocol.hpp"
#include "iphone_srf/usb_port.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/time/timer.hpp"

namespace iphone_srf {

// An iPhone on USB that runs the SensorStream app, as a sensor of the robot (or of a hand-held camera).
// Publishes what is enabled — imu/data (Imu), color_image/compressed (Image "jpeg"), depth_image (Image "16UC1"),
// pointcloud (PointCloud2), gps/fix (NavSatFix) — and its health on `diagnostics` (state, waiting, reconnects, connected, <data>_rate, bad_messages, sample_age,
// clock_offset, angular_speed, acceleration). Publishes no TF: the pose comes from whoever fuses the IMU (srf-localization's EkfNode).
//
// Parameters:
//   enable_imu true, enable_color false, enable_depth false, enable_pointcloud false, enable_gps false (tells where you are) —
//   switch at run time through <node>/set_parameters; the connection stays
// Read-only:
//   imu_topic "imu/data", color_topic "color_image/compressed", depth_topic "depth_image", pointcloud_topic "pointcloud",
//   gps_topic "gps/fix"
//   imu_frame "imu_link", usbmuxd_socket "/var/run/usbmuxd", port 2345
// Changeable:
//   diagnostics_period 1.0 s, data_timeout 1.0 s (gps: 10 s more), diagnostics_name "iPhone"
class SensorStreamNode final : public srf_engine::Node {
 public:
  explicit SensorStreamNode(srf_engine::Context& context, std::string name = "sensor_stream",
                            std::map<std::string, srf_engine::ParamValue> parameters = {});
  ~SensorStreamNode() override;

 private:
  static constexpr std::size_t kKinds = 5;  // sensor_stream::Data

  [[nodiscard]] std::string read_frames();                      // the port's thread, one connection
  void on_message(const std::uint8_t* data, std::size_t size);  // the port's thread
  void publish_diagnostics();

  std::array<srf_engine::Parameter<bool>, kKinds> enabled_;  // off = not decoded either
  std::array<std::string, kKinds> topics_;
  std::string imu_frame_;
  ClockOffset clock_;     // (the port's thread)
  bool renewed_ = false;  // (the port's thread) a silent connection was already replaced once

  struct Counts {
    std::array<std::uint64_t, kKinds> messages{};
    std::array<double, kKinds> at{-1.0, -1.0, -1.0, -1.0, -1.0};  // local time of the last one (or of switching it on), < 0 = none yet
    double connected_at = 0.0;
    double any_at = -1.0;  // the last message of any kind, also one that is switched off or unknown; < 0 = none yet
    std::uint64_t reconnects = 0;  // connections that brought messages again
    std::uint64_t bad = 0;
    double angular_speed = 0.0;  // rad/s
    double acceleration = 0.0;   // m/s²
    std::optional<double> clock_offset;  // s, published stamp - the phone's own
  };
  std::mutex mutex_;
  Counts counts_;    // (mutex_)
  Counts reported_;  // (timer)
  double reported_at_ = 0.0;
  std::string said_;  // the last status that was logged
  srf_engine::Parameter<double> data_timeout_;
  srf_engine::Parameter<std::string> diagnostics_name_;
  srf_engine::Timer diagnostics_timer_;
  UsbPort usb_;
};

}  // namespace iphone_srf
