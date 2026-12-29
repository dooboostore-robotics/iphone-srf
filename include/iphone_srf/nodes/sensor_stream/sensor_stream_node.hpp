#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iphone_srf/clock_offset.hpp"
#include "iphone_srf/nodes/sensor_stream/sensor_stream_protocol.hpp"
#include "iphone_srf/phone_port.hpp"
#include "srf_engine/lifecycle/lifecycle_node.hpp"

namespace iphone_srf {

class TouchArea;

// An iPhone that runs the SensorStream app, on USB or over Wi-Fi, as a sensor of the robot (or of a hand-held camera).
// Publishes what is enabled — imu/data (Imu), color_image/compressed (Image "jpeg"), depth_image (Image "16UC1"),
// pointcloud (PointCloud2), gps/fix (NavSatFix) — and its health on `diagnostics` (state, waiting, reconnects, connected, <data>_rate, bad_messages, sample_age,
// clock_offset, angular_speed, acceleration). Publishes no TF: the pose comes from whoever fuses the IMU (srf-localization's EkfNode).
//
// A viewer can press the phone's screen (the app itself sends no touches): what it sends on touch_input is published on `touch`, 50 times a second,
// also while nobody presses — iphone_srf/touch.hpp
//
// States (LifecycleNode, srf-engine docs/lifecycle.md): configure looks for the phone, active publishes, cleanup closes the connection. It starts by itself.
// Active with the first data of a connection, inactive while there is no connection — unless a person deactivated it: then it stays off.
// Touches need no phone: they go on while it is away, and stop when a person deactivates the node.
//
// Parameters:
//   enable_touch false: publish `touch`; works without a phone too
//   enable_imu true, enable_color false, enable_depth false, enable_pointcloud false, enable_gps false (tells where you are) —
//   switch at run time through <node>/set_parameters; the connection stays
// Read-only:
//   prefix "": the name of this phone when there are several, "iphone_left" → the topics iphone_left/imu/data …, the frames iphone_left_imu_link …, and that
//     name on `diagnostics`. The viewer plugins are given the same prefix and expect the node to be called <prefix>/sensor_stream
//   imu_topic "imu/data", color_topic "color_image/compressed", depth_topic "depth_image", pointcloud_topic "pointcloud",
//   gps_topic "gps/fix"
//   touch_topic "touch" (the viewers send to <touch_topic>_input)
//   imu_frame "imu_link"
//   connection "usb": usbmuxd_socket "/var/run/usbmuxd", port 2345 (the app's, on the phone)
//              "wifi": wifi_port 5678 (on this computer: the app is given its address). Not encrypted, and whoever is on the network can connect
// Changeable:
//   color_decimation 1 (1, 2, 4 or 8: the picture is published at 1/N of its width and height), pointcloud_decimation 1 (every Nth point) —
//   less work for whoever reads them; the phone still sends everything over the cable
//   max_delay 0 s: when the data comes later than this, skip to the newest (0 = off). A phone that is given more to send than the cable carries
//   queues it, and the data gets older and older; a new connection empties that queue. `delay` on `diagnostics` tells how old the data is,
//   against the fastest message of this connection, `skips` how often it was skipped. USB only: over Wi-Fi the app does not come back by itself (seen on an iPhone 11 Pro Max)
//   diagnostics_period 1.0 s, data_timeout 1.0 s (gps: 10 s more), diagnostics_name "iPhone"
class SensorStreamNode final : public srf_engine::LifecycleNode {
 public:
  explicit SensorStreamNode(srf_engine::Context& context, std::string name = "sensor_stream",
                            std::map<std::string, srf_engine::ParamValue> parameters = {});
  ~SensorStreamNode() override;

 private:
  CallbackReturn on_configure(const State& previous) override;
  CallbackReturn on_activate(const State& previous) override;
  CallbackReturn on_deactivate(const State& previous) override;
  CallbackReturn on_cleanup(const State& previous) override;
  [[nodiscard]] bool there() const { return there_ && port_->is_connected(); }
  [[nodiscard]] std::string trouble() const;
  static constexpr std::size_t kKinds = 5;  // sensor_stream::Data

  [[nodiscard]] std::string read_frames();                      // the port's thread, one connection
  // Read one piece of the stream; message = a whole message, or empty. nullptr, or why the connection is over
  [[nodiscard]] const char* read_usb(std::span<const std::uint8_t>& message);
  [[nodiscard]] const char* read_wifi(std::span<const std::uint8_t>& message);
  void on_message(const std::uint8_t* data, std::size_t size);  // the port's thread
  void publish_diagnostics();
  void publish_touch();

  std::array<srf_engine::Parameter<bool>, kKinds> enabled_;  // off = not decoded either
  std::array<std::string, kKinds> topics_;
  const std::string prefix_;  // before imu_frame_
  std::string imu_frame_;
  const bool wifi_;
  struct Chunks {
    std::uint32_t next = 0;
    std::vector<std::uint8_t> bytes;
  };
  std::map<std::uint32_t, Chunks> chunks_;  // (the port's thread) by message id
  std::vector<std::uint8_t> body_;          // (the port's thread) the last frame or message
  ClockOffset clock_;     // (the port's thread)
  bool behind_ = false, skipping_ = false;  // (the port's thread) later than max_delay · this connection was made for that
  std::optional<double> fastest_;  // (the port's thread) smallest arrival - phone stamp of this connection
  std::atomic<bool> there_{false};  // data came on this connection
  std::atomic<bool> touch_off_{false};  // a person switched the node off
  bool renewed_ = false;  // (the port's thread) a silent connection was already replaced once

  struct Counts {
    std::array<std::uint64_t, kKinds> messages{};
    std::array<double, kKinds> at{-1.0, -1.0, -1.0, -1.0, -1.0};  // local time of the last one (or of switching it on), < 0 = none yet
    double connected_at = 0.0;
    double any_at = -1.0;  // the last message of any kind, also one that is switched off or unknown; < 0 = none yet
    std::uint64_t reconnects = 0;  // connections that brought messages again
    std::uint64_t bad = 0;
    std::uint64_t skips = 0;     // new connections because of max_delay
    double skipped_at = -1e9;    // local time of the last one
    double delay = 0.0;          // s, of the last message
    double angular_speed = 0.0;  // rad/s
    double acceleration = 0.0;   // m/s²
    std::optional<double> clock_offset;  // s, published stamp - the phone's own
  };
  std::mutex mutex_;
  Counts counts_;    // (mutex_)
  Counts reported_;  // (timer)
  double reported_at_ = 0.0;
  std::string said_;  // the last status that was logged
  srf_engine::Parameter<std::int64_t> color_decimation_, pointcloud_decimation_;
  srf_engine::Parameter<double> max_delay_;
  srf_engine::Parameter<double> data_timeout_;
  srf_engine::Parameter<std::string> diagnostics_name_;
  std::unique_ptr<TouchArea> touch_;  // (mutex_)
  srf_engine::Parameter<bool> touch_enabled_;
  std::string touch_topic_;
  std::uint64_t touches_ = 0;  // (timer) published since the last report
  srf_engine::Timer diagnostics_timer_, touch_timer_;
  std::unique_ptr<PhonePort> port_;
};

}  // namespace iphone_srf
