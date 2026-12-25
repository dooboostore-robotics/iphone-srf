#pragma once

// The iPhone's pictures the way an RGB-D camera gives them, for nodes that want raw images (gaussian_splatting of srf-point-cloud-reconstruction).
//   in    <color_topic> Image jpeg · <depth_topic> Image 16UC1 · <pointcloud_topic> PointCloud2 (the app sends depth or a cloud: a cloud is turned back into
//         a depth image, and is ignored while depth images come)
//   out   <output>/color/image_raw Image rgb8 · <output>/depth/image_rect_raw Image 16UC1 (mm, 0 = not measured), each with its camera_info beside it.
//         In pairs taken no more than 20 ms apart, color first: the app sends them apart and in any order. The camera_info of the depth image comes with every
//         one that arrives. Stamps as they came. Both in the frame of the depth camera: color and depth come from the same lens
// Parameters (read-only):
//   color_topic "color_image/compressed", depth_topic "depth_image", pointcloud_topic "pointcloud", output "camera",
//   width, height, fx, fy, cx, cy: the lens of the depth image in px, all six (the app does not send it)
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"

namespace iphone_srf {

class RgbdNode final : public srf_engine::Node {
 public:
  explicit RgbdNode(srf_engine::Context& context, std::string name = "rgbd", std::map<std::string, srf_engine::ParamValue> parameters = {});
  ~RgbdNode() override;
  RgbdNode(const RgbdNode&) = delete;
  RgbdNode& operator=(const RgbdNode&) = delete;

 private:
  void on_color(const srf_engine::msgs::Image& jpeg);
  void on_depth(const srf_engine::msgs::Image& depth);
  void on_cloud(const srf_engine::msgs::PointCloud2& cloud);
  void publish_depth(srf_engine::msgs::Image depth);  // now, or after the picture that belongs to it
  [[nodiscard]] srf_engine::msgs::CameraInfo lens(const srf_engine::msgs::Header& header, std::uint32_t width, std::uint32_t height) const;

  std::uint32_t width_ = 0, height_ = 0;
  double fx_ = 0.0, fy_ = 0.0, cx_ = 0.0, cy_ = 0.0;
  std::mutex mutex_;  // the four below
  std::string frame_;  // of the depth camera, "" until it is known
  double depth_seen_ = -1e18, color_seen_ = -1e18;
  std::optional<srf_engine::msgs::Image> waiting_;  // the last depth image, until its picture comes
  srf_engine::Publisher<srf_engine::msgs::Image> color_publisher_, depth_publisher_;
  srf_engine::Publisher<srf_engine::msgs::CameraInfo> color_info_publisher_, depth_info_publisher_;
};

}  // namespace iphone_srf
