#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "iphone_srf/jpeg_shrink.hpp"
#include "iphone_srf/usb_port.hpp"
#include "iphone_srf/wifi_port.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/util/strings.hpp"
#include "touch_area.hpp"

namespace iphone_srf {

using sensor_stream::Data;

namespace {
constexpr double kGpsPause = 10.0;  // s that a fix may take longer than other data: about one comes in a second, and the first one takes a while
constexpr double kOnlyHeartbeats = 5.0;  // s
constexpr double kTouchPeriod = 0.02;    // s, as the IMU of a real phone
constexpr double kSkipsTold = 10.0;      // s
constexpr std::uint32_t kMaxFrame = 64U << 20;
constexpr std::size_t kMaxOpen = 64;     // messages that are being put together at once (Wi-Fi)
constexpr const char* kUnknown = "unknown data on the app's port";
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
bool prefix_ok(const std::string& prefix) { return prefix.empty() || (prefix.front() != '/' && prefix.back() != '/' && prefix.find_first_of(" #:") == std::string::npos); }
double length(const srf_engine::msgs::Vector3& v) { return std::hypot(v.x, v.y, v.z); }
std::uint32_t big_endian(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8 | p[3];
}

bool shrink(srf_engine::msgs::Image& image, std::int64_t decimation) {
  if (decimation <= 1 || image.encoding != "jpeg") return true;
  std::vector<std::uint8_t> full(image.data.begin(), image.data.end());
  auto small = shrink_jpeg(full, static_cast<int>(decimation), image.width, image.height);
  if (small.empty()) return false;
  image.data.assign(small.begin(), small.end());
  return true;
}

void thin_out(srf_engine::msgs::PointCloud2& cloud, std::int64_t decimation) {
  const std::size_t step = cloud.point_step, every = static_cast<std::size_t>(std::max<std::int64_t>(decimation, 1));
  if (every <= 1 || step == 0) return;
  const std::size_t points = cloud.data.size() / step;
  std::size_t kept = 0;
  for (std::size_t at = 0; at < points; at += every, ++kept) std::memmove(cloud.data.data() + kept * step, cloud.data.data() + at * step, step);
  cloud.data.resize(kept * step);
  cloud.height = 1;
  cloud.width = static_cast<std::uint32_t>(kept);
  cloud.row_step = static_cast<std::uint32_t>(kept * step);
}
}  // namespace

SensorStreamNode::SensorStreamNode(srf_engine::Context& context, std::string name, std::map<std::string, srf_engine::ParamValue> parameters)
    : LifecycleNode(context, std::move(name), std::move(parameters)),
      prefix_(declare_parameter<std::string>("prefix", "", read_only(), prefix_ok).value()),
      imu_frame_(declare_parameter<std::string>("imu_frame", "imu_link", read_only()).value()),
      wifi_(declare_parameter<std::string>("connection", "usb", read_only()).value() == "wifi") {
  const auto connection = get_parameter_as<std::string>("connection");
  const std::string usbmuxd = declare_parameter<std::string>("usbmuxd_socket", "/var/run/usbmuxd", read_only());
  const int usb_port = static_cast<int>(declare_parameter<std::int64_t>("port", 2345, read_only()).value());
  const int wifi_port = static_cast<int>(declare_parameter<std::int64_t>("wifi_port", 5678, read_only(), [](std::int64_t n) { return n >= 0 && n <= 65535; }).value());
  if (!wifi_ && connection != "usb") throw std::invalid_argument("SensorStreamNode: connection is \"usb\" or \"wifi\", not \"" + connection + "\"");
  if (wifi_) port_ = std::make_unique<WifiPort>(wifi_port);
  else port_ = std::make_unique<UsbPort>(UsbPort::Options{usbmuxd, usb_port});
  for (std::size_t kind = 0; kind < kKinds; ++kind) {
    enabled_[kind] = declare_parameter<bool>(std::string("enable_") + kNames[kind], kind == 0, nullptr, [this, kind](const bool&) {
      std::lock_guard<std::mutex> lock(mutex_);
      counts_.at[kind] = now();  // just switched on: give it data_timeout before it is missed
    });
    topics_[kind] = (prefix_.empty() ? "" : prefix_ + "/") + declare_parameter<std::string>(std::string(kNames[kind]) + "_topic", kTopics[kind], read_only()).value();
  }
  touch_ = std::make_unique<TouchArea>();
  touch_enabled_ = declare_parameter<bool>("enable_touch", false, nullptr, [this](const bool&) {
    const std::lock_guard<std::mutex> lock(mutex_);
    touch_->release();
  });
  touch_topic_ = (prefix_.empty() ? "" : prefix_ + "/") + declare_parameter<std::string>("touch_topic", "touch", read_only()).value();
  subscribe<srf_engine::msgs::String>(touch_topic_ + "_input", [this](const srf_engine::msgs::String& message) {
    if (!touch_enabled_.value()) return;
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!touch_->press(message.data, now())) ++counts_.bad;
  });
  touch_timer_ = create_timer(kTouchPeriod, [this] { publish_touch(); });
  const double period = declare_parameter<double>("diagnostics_period", 1.0, positive, [this](const double& value) {
    diagnostics_timer_.cancel();
    diagnostics_timer_ = create_timer(value, [this] { publish_diagnostics(); });
  });
  color_decimation_ = declare_parameter<std::int64_t>("color_decimation", 1, [](std::int64_t n) { return n == 1 || n == 2 || n == 4 || n == 8; });
  pointcloud_decimation_ = declare_parameter<std::int64_t>("pointcloud_decimation", 1, [](std::int64_t n) { return n >= 1; });
  max_delay_ = declare_parameter<double>("max_delay", 0.0, [](double value) { return value >= 0.0; });
  data_timeout_ = declare_parameter<double>("data_timeout", 1.0, positive);
  diagnostics_name_ = declare_parameter<std::string>("diagnostics_name", prefix_.empty() ? "iPhone" : prefix_);
  reported_at_ = now();
  diagnostics_timer_ = create_timer(period, [this] { publish_diagnostics(); });
  create_wall_timer(0.1, [this] {
    if (!port_->is_connected()) there_ = false;  // cut to skip what came late, and the phone did not come back
    const bool here = there();
    follow_device(here, here ? "data comes" : trouble());
  });
  autostart();
}

SensorStreamNode::CallbackReturn SensorStreamNode::on_configure(const State&) {
  port_->start([this] {
    std::string why = read_frames();
    if (!why.empty()) there_ = false;  // "" = it only skips what came late, and is back at once
    return why;
  });
  return CallbackReturn::SUCCESS;
}

SensorStreamNode::CallbackReturn SensorStreamNode::on_activate(const State&) {
  touch_off_ = false;
  if (there()) return CallbackReturn::SUCCESS;
  set_reason(trouble());
  return CallbackReturn::FAILURE;  // active when data comes
}

SensorStreamNode::CallbackReturn SensorStreamNode::on_deactivate(const State&) {
  touch_off_ = there();  // the phone is there: a person switches the node off, and the touches with it
  return CallbackReturn::SUCCESS;
}

SensorStreamNode::CallbackReturn SensorStreamNode::on_cleanup(const State&) {
  port_->stop();
  there_ = false;
  touch_off_ = true;
  return CallbackReturn::SUCCESS;
}

std::string SensorStreamNode::trouble() const {
  const std::string why = port_->trouble();
  return !why.empty() ? why : port_->is_connected() ? "connected, waiting for data" : "connecting";
}

SensorStreamNode::~SensorStreamNode() {
  shutdown();  // the closed connection is no fault to report: on_cleanup closes it after the timers have ended
}

// USB: PeerTalk frames - version, type, tag, size, then the payload. Type 200 = length + one message, 201 = heartbeat
const char* SensorStreamNode::read_usb(std::span<const std::uint8_t>& message) {
  std::array<std::uint8_t, 16> header{};
  if (!port_->read(header.data(), header.size())) return PhonePort::kEnded;
  const std::uint32_t type = big_endian(header.data() + 4), size = big_endian(header.data() + 12);
  if (size > kMaxFrame) return kUnknown;
  body_.resize(size);
  if (!port_->read(body_.data(), size)) return PhonePort::kEnded;
  if (type != 200 || size < 4) return nullptr;
  if (const std::uint32_t length = big_endian(body_.data()); length <= size - 4) message = std::span(body_).subspan(4, length);
  return nullptr;
}

// Wi-Fi: a message comes in chunks - message id, number of the chunk from 0, 1 byte "last one", size, then the bytes. Chunks of several messages may be mixed
const char* SensorStreamNode::read_wifi(std::span<const std::uint8_t>& message) {
  std::array<std::uint8_t, 13> header{};
  if (!port_->read(header.data(), header.size())) return PhonePort::kEnded;
  const std::uint32_t id = big_endian(header.data()), number = big_endian(header.data() + 4), size = big_endian(header.data() + 9);
  if (number == 0) chunks_[id] = {};
  const auto open = chunks_.find(id);
  std::size_t waiting = 0;  // all unfinished messages together: a wrong sender must not fill the memory
  for (const auto& [other, chunk] : chunks_) waiting += chunk.bytes.size();
  if (open == chunks_.end() || open->second.next != number || chunks_.size() > kMaxOpen || header[8] > 1 || size > kMaxFrame - waiting) return kUnknown;
  auto& bytes = open->second.bytes;
  const std::size_t before = bytes.size();
  bytes.resize(before + size);
  if (!port_->read(bytes.data() + before, size)) return PhonePort::kEnded;
  ++open->second.next;
  if (header[8] == 0) return nullptr;
  body_ = std::move(bytes);
  chunks_.erase(open);
  message = body_;
  return nullptr;
}

// Only the phone talks: the app's own ROS 2 driver sends nothing either, so there is no way to ask the app to start streaming.
std::string SensorStreamNode::read_frames() {
  chunks_.clear();
  const double begin = now();
  fastest_.reset();
  clock_ = {};  // it may be another phone
  behind_ = false;
  bool first = true, before = false;  // no message on this connection yet · there were some on an earlier one
  {
    std::lock_guard<std::mutex> lock(mutex_);
    counts_.connected_at = begin;
    before = counts_.any_at >= 0.0;
  }
  for (;;) {
    std::span<const std::uint8_t> message;  // empty = a heartbeat, or a message that is not complete yet
    if (const char* over = wifi_ ? read_wifi(message) : read_usb(message)) return over;
    if (message.empty()) {
      // After a replug the app may keep the connection alive without sending. A new connection is all this side can try; once, it must not get in the user's way
      if (!wifi_ && first && before && !renewed_ && now() - begin > kOnlyHeartbeats) {
        renewed_ = true;
        return "the app is connected but sends nothing - connecting once more";
      }
      continue;
    }
    renewed_ = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      counts_.any_at = now();
      if (first && before && !skipping_) ++counts_.reconnects;
    }
    if (first) {
      there_ = true;
      follow_device(true, "data comes");  // here, not in the timer: the first message goes out too
    }
    first = skipping_ = false;
    on_message(message.data(), message.size());
    if (behind_) {  // the app forgets its queue with the connection and goes on with what it measures now (seen on an iPhone 11 Pro Max: 0.02 s later)
      skipping_ = true;
      return {};
    }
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
    if (*kind != Data::Gps) {
      fastest_ = std::min(fastest_.value_or(arrived - phone_stamp), arrived - phone_stamp);
      const double delay = arrived - phone_stamp - *fastest_;
      std::lock_guard<std::mutex> lock(mutex_);
      counts_.delay = delay;
      if (!wifi_ && max_delay_.value() > 0.0 && delay > max_delay_.value()) {
        ++counts_.skips;
        counts_.skipped_at = arrived;
        behind_ = true;
        return;
      }
    }
    if constexpr (std::is_same_v<decltype(message), std::optional<srf_engine::msgs::PointCloud2>>) thin_out(*message, pointcloud_decimation_.value());
    if constexpr (std::is_same_v<decltype(message), std::optional<srf_engine::msgs::Image>>) {
      if (*kind == Data::Color && !shrink(*message, color_decimation_.value())) {
        std::lock_guard<std::mutex> lock(mutex_);
        ++counts_.bad;
        return;
      }
    }
    message->header.stamp = clock_.to_local(phone_stamp, arrived, *kind == Data::Imu);
    if (*kind == Data::Imu) message->header.frame_id = imu_frame_;
    if (!prefix_.empty()) message->header.frame_id = prefix_ + "_" + message->header.frame_id;  // two phones name their frames alike
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (*kind != Data::Gps) counts_.clock_offset = message->header.stamp - phone_stamp;  // nobody says that a fix has the same clock
      ++counts_.messages[index];
      counts_.at[index] = arrived;
      if constexpr (std::is_same_v<decltype(message), std::optional<srf_engine::msgs::Imu>>) {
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

void SensorStreamNode::publish_touch() {
  if (!touch_enabled_.value() || touch_off_) return;
  const double time = now();
  srf_engine::Json json;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    json = touch_->at(time).to_json();
  }
  auto header = srf_engine::Json::object();
  header["stamp"] = time;
  json["header"] = std::move(header);
  context().topics().publish(resolve_name(touch_topic_), srf_engine::msgs::String{json.dump()}, srf_engine::QOS_SENSOR_DATA);  // not as this node: it needs no phone, so it goes on while the node is inactive for the lack of one
  ++touches_;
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
  const bool connected = port_->is_connected();
  const bool ever = counts.any_at >= 0.0, silent = !ever || time - counts.any_at > data_timeout_.value();
  add("connected", connected ? "true" : "false");
  add("connection", wifi_ ? "wifi " + std::to_string(get_parameter_as<std::int64_t>("wifi_port")) : "usb");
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
  add("touch_rate", touch_enabled_.value() ? fixed(elapsed > 0.0 ? static_cast<double>(touches_) / elapsed : 0.0, 1) : "off");
  touches_ = 0;
  add("bad_messages", std::to_string(counts.bad));
  add("delay", fixed(counts.delay));  // s
  if (!wifi_ && max_delay_.value() > 0.0) add("skips", std::to_string(counts.skips));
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
    status.message = port_->trouble();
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
    status.message = all_off ? "connected, everything is off" : time - counts.skipped_at < kSkipsTold ? "ok - the cable is full, skipping to the newest data" : "ok";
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
      logger().info("%s: %s", status.name.c_str(), said_.c_str());
    } else {
      logger().warn("%s: %s", status.name.c_str(), said_.c_str());
    }
  }
  status.message += since;  // not in the log: it changes every second
  srf_engine::msgs::DiagnosticArray array;
  array.header.stamp = time;
  array.status.push_back(std::move(status));
  publish("diagnostics", std::move(array));
}

}  // namespace iphone_srf
