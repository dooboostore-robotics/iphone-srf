#include "iphone_srf/nodes/rgbd/rgbd_node.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

#include "iphone_srf/jpeg_shrink.hpp"
#include "srf_engine/cloud_io.hpp"
#include "srf_engine/qos.hpp"

namespace iphone_srf {

namespace msgs = srf_engine::msgs;

namespace {
constexpr double kPairWithin = 0.02;  // s
constexpr double kDepthPause = 1.0;  // s without a depth image before clouds are used
}

RgbdNode::RgbdNode(srf_engine::Context& context, std::string name, std::map<std::string, srf_engine::ParamValue> parameters) : Node(context, std::move(name), std::move(parameters)) {
  const msgs::rcl_interfaces::ParameterDescriptor read_only{.read_only = true};
  const std::string color = declare_parameter<std::string>("color_topic", "color_image/compressed", read_only);
  const std::string depth = declare_parameter<std::string>("depth_topic", "depth_image", read_only);
  const std::string cloud = declare_parameter<std::string>("pointcloud_topic", "pointcloud", read_only);
  const std::string output = declare_parameter<std::string>("output", "camera", read_only);
  const std::int64_t width = declare_parameter<std::int64_t>("width", 0, read_only), height = declare_parameter<std::int64_t>("height", 0, read_only);
  fx_ = declare_parameter<double>("fx", 0.0, read_only), fy_ = declare_parameter<double>("fy", 0.0, read_only);
  cx_ = declare_parameter<double>("cx", 0.0, read_only), cy_ = declare_parameter<double>("cy", 0.0, read_only);
  if (width <= 0 || height <= 0 || width > 8192 || height > 8192 || !(fx_ > 0.0) || !(fy_ > 0.0) || !(cx_ > 0.0) || !(cy_ > 0.0)) throw std::invalid_argument("RgbdNode: give the lens: width, height, fx, fy, cx and cy");
  width_ = static_cast<std::uint32_t>(width), height_ = static_cast<std::uint32_t>(height);

  color_publisher_ = create_publisher<msgs::Image>(output + "/color/image_raw", srf_engine::QOS_SENSOR_DATA);
  color_info_publisher_ = create_publisher<msgs::CameraInfo>(output + "/color/camera_info", srf_engine::QOS_SENSOR_DATA);
  depth_publisher_ = create_publisher<msgs::Image>(output + "/depth/image_rect_raw", srf_engine::QOS_SENSOR_DATA);
  depth_info_publisher_ = create_publisher<msgs::CameraInfo>(output + "/depth/camera_info", srf_engine::QOS_SENSOR_DATA);
  subscribe<msgs::Image>(color, [this](const msgs::Image& m) { on_color(m); }, srf_engine::QOS_SENSOR_DATA);
  subscribe<msgs::Image>(depth, [this](const msgs::Image& m) { on_depth(m); }, srf_engine::QOS_SENSOR_DATA);
  subscribe<msgs::PointCloud2>(cloud, [this](const msgs::PointCloud2& m) { on_cloud(m); }, srf_engine::QOS_SENSOR_DATA);
}

RgbdNode::~RgbdNode() { shutdown(); }  // no callback may touch the members below any more

msgs::CameraInfo RgbdNode::lens(const msgs::Header& header, std::uint32_t width, std::uint32_t height) const {
  const double sx = static_cast<double>(width) / width_, sy = static_cast<double>(height) / height_;
  msgs::CameraInfo info;
  info.header = header, info.width = width, info.height = height;
  info.k = {fx_ * sx, 0.0, (cx_ + 0.5) * sx - 0.5, 0.0, fy_ * sy, (cy_ + 0.5) * sy - 0.5, 0.0, 0.0, 1.0};
  return info;
}

void RgbdNode::on_color(const msgs::Image& jpeg) {
  msgs::Image image;
  image.header.stamp = jpeg.header.stamp;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    image.header.frame_id = frame_;
  }
  if (image.header.frame_id.empty() || color_publisher_.get_subscription_count() == 0) return;
  image.data = decode_jpeg(jpeg.data, 1, image.width, image.height);
  if (image.data.empty()) return logger().warn_throttle(5.0, "a picture cannot be decoded (%s, %zu bytes)", jpeg.encoding.c_str(), jpeg.data.size());
  image.encoding = "rgb8", image.step = image.width * 3;
  color_info_publisher_.publish(lens(image.header, image.width, image.height));
  const double stamp = image.header.stamp;
  color_publisher_.publish(std::move(image));
  std::optional<msgs::Image> depth;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    color_seen_ = stamp;
    if (waiting_ && std::abs(waiting_->header.stamp - stamp) <= kPairWithin) depth.swap(waiting_);
  }
  if (depth) depth_publisher_.publish(std::move(*depth));
}

void RgbdNode::on_depth(const msgs::Image& depth) {
  if (depth.width != width_ || depth.height != height_)
    return logger().warn_throttle(5.0, "the depth image is %u x %u, the lens is given for %u x %u: not used", depth.width, depth.height, width_, height_);
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    depth_seen_ = depth.header.stamp;
  }
  publish_depth(depth);
}

void RgbdNode::on_cloud(const msgs::PointCloud2& cloud) {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (std::abs(cloud.header.stamp - depth_seen_) < kDepthPause) return;  // made from the depth image, which is better
  }
  std::vector<std::array<float, 3>> points;
  std::vector<std::array<std::uint8_t, 3>> colors;
  if (!srf_engine::read_cloud(cloud, points, colors)) return;
  msgs::Image depth;
  depth.header = cloud.header, depth.width = width_, depth.height = height_, depth.encoding = "16UC1", depth.step = width_ * 2;
  std::vector<std::uint16_t> mm(static_cast<std::size_t>(width_) * height_, 0);
  for (const auto& [x, y, z] : points) {
    if (!std::isfinite(x) || !std::isfinite(y) || !(z > 0.0F) || !(z < 65.0F)) continue;
    const double u = std::round(x / z * fx_ + cx_), v = std::round(y / z * fy_ + cy_);
    if (u < 0.0 || v < 0.0 || u >= width_ || v >= height_) continue;
    auto& at = mm[static_cast<std::size_t>(v) * width_ + static_cast<std::size_t>(u)];
    if (const auto now = static_cast<std::uint16_t>(std::lround(z * 1000.0F)); at == 0 || now < at) at = now;  // the nearest hides the others
  }
  depth.data.resize(mm.size() * 2);
  std::memcpy(depth.data.data(), mm.data(), depth.data.size());
  publish_depth(std::move(depth));
}

void RgbdNode::publish_depth(msgs::Image depth) {
  depth_info_publisher_.publish(lens(depth.header, depth.width, depth.height));
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    frame_ = depth.header.frame_id;
    if (std::abs(depth.header.stamp - color_seen_) > kPairWithin) {
      waiting_ = std::move(depth);
      return;
    }
  }
  depth_publisher_.publish(std::move(depth));
}

}  // namespace iphone_srf
