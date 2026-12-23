#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic.hpp"
#include "srf_engine/util/strings.hpp"

namespace iphone_srf {

using sensor_stream::Data;

namespace {
constexpr double kGpsPause = 10.0;  // s that a fix may take longer than other data: about one comes in a second, and the first one takes a while
constexpr double kOnlyHeartbeats = 5.0;  // s
constexpr std::uint32_t kMaxFrame = 64U << 20;
constexpr std::array<const char*, 5> kNames{"imu", "color", "depth", "pointcloud", "gps"};  // sensor_stream::Data
constexpr std::array<const char*, 5> kTopics{"imu/data", "color_image/compressed", "depth_image", "pointcloud", "gps/fix"};  // as the app's ROS 2 driver

const srf_engine::msgs::rcl_interfaces::ParameterDescriptor& read_only() {
  static const srf_engine::msgs::rcl_interfaces::ParameterDescriptor descriptor = [] {
    srf_engine::msgs::rcl_interfaces::ParameterDescriptor d;
    d.read_only = true;
    return d;
  }();
  return descriptor;
}
bool positive(double value) { return value > 0.0; }
double length(const srf_engine::msgs::Vector3& v) { return std::hypot(v.x, v.y, v.z); }
std::uint32_t big_endian(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8 | p[3];
}
}  // namespace

SensorStreamNode::SensorStreamNode(srf_engine::Context& context, std::string name, std::map<std::string, srf_engine::ParamValue> parameters)
    : Node(context, std::move(name), std::move(parameters)),
      imu_frame_(declare_parameter<std::string>("imu_frame", "imu_link", read_only()).value()),
      usb_({declare_parameter<std::string>("usbmuxd_socket", "/var/run/usbmuxd", read_only()).value(),
            static_cast<int>(declare_parameter<std::int64_t>("port", 2345, read_only()).value())}) {
  for (std::size_t kind = 0; kind < kKinds; ++kind) {
    enabled_[kind] = declare_parameter<bool>(std::string("enable_") + kNames[kind], kind == 0, nullptr, [this, kind](const bool&) {
      std::lock_guard<std::mutex> lock(mutex_);
      counts_.at[kind] = now();  // just switched on: give it data_timeout before it is missed
    });
    topics_[kind] = declare_parameter<std::string>(std::string(kNames[kind]) + "_topic", kTopics[kind], read_only()).value();
  }
  const double period = declare_parameter<double>("diagnostics_period", 1.0, positive, [this](const double& value) {
    diagnostics_timer_.cancel();
    diagnostics_timer_ = create_timer(value, [this] { publish_diagnostics(); });
  });
  data_timeout_ = declare_parameter<double>("data_timeout", 1.0, positive);
  diagnostics_name_ = declare_parameter<std::string>("diagnostics_name", "iPhone");
  reported_at_ = now();
  usb_.start([this] { return read_frames(); });
  diagnostics_timer_ = create_timer(period, [this] { publish_diagnostics(); });
}

SensorStreamNode::~SensorStreamNode() {
  shutdown();  // first: the closed connection is no fault to report
  usb_.stop();
}

// PeerTalk frames: version, type, tag, size (big endian), then the payload. Type 200 = length + one message, 201 = heartbeat.
// Only the phone talks: the app's own ROS 2 driver sends nothing either, so there is no way to ask the app to start streaming.
std::string SensorStreamNode::read_frames() {
  std::vector<std::uint8_t> body;
  const double begin = now();
  bool first = true, before = false;  // no message on this connection yet · there were some on an earlier one
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts_.connected_at = begin;
    before = counts_.any_at >= 0.0;
  }
  for (;;) {
    std::array<std::uint8_t, 16> header{};
    if (!usb_.read(header.data(), header.size())) return UsbPort::kEnded;
    const std::uint32_t type = big_endian(header.data() + 4);
    const std::uint32_t size = big_endian(header.data() + 12);
    if (size > kMaxFrame) return "unknown data on the app's port";
    body.resize(size);
    if (!usb_.read(body.data(), size)) return UsbPort::kEnded;
    if (type != 200 || size < 4) {
      // After a replug the app may keep the connection alive without sending. A new connection is all this side can try; once, it must not get in the user's way
      if (first && before && !renewed_ && now() - begin > kOnlyHeartbeats) {
        renewed_ = true;
        return "the app is connected but sends nothing - connecting once more";
      }
      continue;
    }
    renewed_ = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      counts_.any_at = now();
      if (first && before) ++counts_.reconnects;
    }
    first = false;
    const std::uint32_t length = big_endian(body.data());
    if (length <= size - 4) on_message(body.data() + 4, length);
  }
}

void SensorStreamNode::on_message(const std::uint8_t* data, std::size_t size) {
  const auto kind = sensor_stream::kind_of(data, size);
  if (!kind) return;
  const auto index = static_cast<std::size_t>(*kind);
  if (!enabled_[index].value()) return;
  const double arrived = now();
  const auto send = [&](auto message) {
    if (!message) {
      std::lock_guard<std::mutex> lock(mutex_);
      ++counts_.bad;
      return;
    }
    const double phone_stamp = message->header.stamp;
    message->header.stamp = clock_.to_local(phone_stamp, arrived, *kind == Data::Imu);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (*kind != Data::Gps) counts_.clock_offset = message->header.stamp - phone_stamp;  // nobody says that a fix has the same clock
      ++counts_.messages[index];
      counts_.at[index] = arrived;
      if constexpr (std::is_same_v<decltype(message), std::optional<srf_engine::msgs::Imu>>) {
        message->header.frame_id = imu_frame_;
        counts_.angular_speed = length(message->angular_velocity);
        counts_.acceleration = length(message->linear_acceleration);
      }
    }
    publish(topics_[index], std::move(*message), srf_engine::QOS_SENSOR_DATA);
  };
  switch (*kind) {
    case Data::Imu: send(sensor_stream::parse_imu(data, size)); break;
    case Data::Color: send(sensor_stream::parse_color(data, size)); break;
    case Data::Depth: send(sensor_stream::parse_depth(data, size)); break;
    case Data::PointCloud: send(sensor_stream::parse_point_cloud(data, size)); break;
    case Data::Gps: send(sensor_stream::parse_gps(data, size)); break;
  }
}

void SensorStreamNode::publish_diagnostics() {
  using srf_engine::strings::fixed;
  const double time = now();
  Counts counts;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts = counts_;
  }
  const double elapsed = time - reported_at_;
  const auto fresh = [&](std::size_t kind) { return counts.at[kind] >= 0.0 && time - counts.at[kind] <= data_timeout_.value() + (kind == static_cast<std::size_t>(Data::Gps) ? kGpsPause : 0.0); };

  srf_engine::msgs::DiagnosticStatus status;
  status.name = diagnostics_name_.value();
  status.hardware_id = "SensorStream";
  const auto add = [&status](std::string key, std::string value) { status.values.push_back({std::move(key), std::move(value)}); };
  const bool connected = usb_.is_connected();
  const bool ever = counts.any_at >= 0.0, silent = !ever || time - counts.any_at > data_timeout_.value();
  add("connected", connected ? "true" : "false");
  std::string missing;
  bool all_off = true;
  for (std::size_t kind = 0; kind < kKinds; ++kind) {
    if (!enabled_[kind].value()) {
      add(std::string(kNames[kind]) + "_rate", "off");
      continue;
    }
    all_off = false;
    if (!fresh(kind)) missing += (missing.empty() ? "" : ", ") + std::string(kNames[kind]);
    const auto messages = static_cast<double>(counts.messages[kind] - reported_.messages[kind]);
    add(std::string(kNames[kind]) + "_rate", fixed(elapsed > 0.0 ? messages / elapsed : 0.0, 1));
  }
  add("bad_messages", std::to_string(counts.bad));
  if (const double newest = *std::max_element(counts.at.begin(), counts.at.end()); newest >= 0.0) add("sample_age", fixed(time - newest));
  if (counts.clock_offset) add("clock_offset", fixed(*counts.clock_offset, 6));  // s: stamp - clock_offset = the phone's own time
  if (enabled_[0].value() && fresh(0)) {
    add("angular_speed", fixed(counts.angular_speed * 180.0 / std::numbers::pi));  // deg/s
    add("acceleration", fixed(counts.acceleration));                               // m/s²
  }

  status.level = 1;
  std::string state = "streaming", since;
  if (!connected) {
    status.level = 2;
    status.message = usb_.trouble();
    if (status.message.empty()) status.message = "connecting";
    state = ever ? "lost" : "starting";
    if (ever) since = " (lost " + fixed(time - counts.any_at, 0) + " s ago, trying every second)";
  } else if (counts.bad != reported_.bad) {
    status.message = "messages with an unexpected form are dropped (bad_messages)";
  } else if (!missing.empty() && silent) {
    state = ever ? "lost" : "starting";
    status.message = time - counts.connected_at <= data_timeout_.value() ? "connected, waiting for data"
                     : ever ? "connected, but the app sends nothing any more - tap Start Streaming in the app again (unplugging can stop it)"
                            : "connected, but the app sends nothing - turn on a sensor and tap Start Streaming in the app";
  } else if (!missing.empty()) {
    status.message = "connected, but no " + missing + " data - turn it on in the app";
  } else {
    status.level = 0;
    status.message = all_off ? "connected, everything is off" : "ok";
    if (all_off) state = "stopped";
    if (!all_off && counts.reconnects > 0) status.message += " (reconnected: " + std::to_string(counts.reconnects) + ")";
  }
  add("state", state);  // as realsense_srf: starting, streaming, lost, stopped (on purpose: everything is off)
  add("waiting", fixed(state == "lost" ? time - counts.any_at : 0.0, 1));  // s without data
  add("reconnects", std::to_string(counts.reconnects));
  reported_ = counts;
  reported_at_ = time;
  if (status.message != said_) {
    said_ = status.message;
    if (status.level == 0) {
      logger().info("iPhone: %s", said_.c_str());
    } else {
      logger().warn("iPhone: %s", said_.c_str());
    }
  }
  status.message += since;  // not in the log: it changes every second
  srf_engine::msgs::DiagnosticArray array;
  array.header.stamp = time;
  array.status.push_back(std::move(status));
  publish("diagnostics", std::move(array));
}

}  // namespace iphone_srf
