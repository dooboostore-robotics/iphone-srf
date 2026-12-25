#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_protocol.hpp"
#include "messages.hpp"
#include "srf_engine/cloud_io.hpp"
#include "test_framework.hpp"

namespace stream = iphone_srf::sensor_stream;

namespace {
template <typename Parse>
auto parse(const Parse& how, const std::string& message) {
  return how(reinterpret_cast<const std::uint8_t*>(message.data()), message.size());
}
}  // namespace

SRF_TEST(sensor_stream_tells_what_a_message_carries) {
  CHECK(parse(stream::kind_of, messages::imu()) == stream::Data::Imu);
  CHECK(parse(stream::kind_of, messages::color()) == stream::Data::Color);
  CHECK(parse(stream::kind_of, messages::depth()) == stream::Data::Depth);
  CHECK(parse(stream::kind_of, messages::point_cloud()) == stream::Data::PointCloud);
  CHECK(parse(stream::kind_of, messages::fix()) == stream::Data::Gps);
  CHECK(!parse(stream::kind_of, messages::bytes(6, "")));
  CHECK(!parse(stream::kind_of, ""));
}

SRF_TEST(sensor_stream_imu_is_decoded) {
  const auto imu = parse(stream::parse_imu, messages::imu());
  CHECK(imu.has_value());
  if (!imu) return;
  CHECK_NEAR(5.0, imu->header.stamp, 1e-9);
  CHECK_NEAR(-0.5 * 9.80665, imu->linear_acceleration.z, 1e-6);
  CHECK_NEAR(-1.0, imu->linear_acceleration_covariance[0], 1e-12);  // no gravity in it
  CHECK_NEAR(0.1, imu->angular_velocity.x, 1e-6);
  CHECK_NEAR(0.0, imu->angular_velocity.y, 1e-12);
  CHECK_NEAR(-1.5, imu->angular_velocity.z, 1e-6);
  CHECK_NEAR(1.0, imu->orientation.w, 1e-12);
  CHECK_NEAR(-1.0, imu->orientation_covariance[0], 1e-12);  // no orientation was sent
  using namespace messages;
  const auto turned = parse(stream::parse_imu, bytes(1, number(1, kStamp) + bytes(4, real(3, 1.0F))));  // half a turn: w is 0 and left out
  CHECK(turned.has_value());
  if (!turned) return;
  CHECK_NEAR(1.0, turned->orientation.z, 1e-12);
  CHECK_NEAR(0.0, turned->orientation.w, 1e-12);
  CHECK_NEAR(0.0, turned->orientation_covariance[0], 1e-12);
}

// Measured on a real iPhone (2026-12-23): pushed towards its top it sends y -0.38, and 0 at rest
SRF_TEST(sensor_stream_acceleration_is_what_ros_expects) {
  using namespace messages;
  const double half = std::sqrt(0.5);
  const auto read = [](std::array<double, 3> sent, std::array<double, 4> q) {
    return parse(stream::parse_imu, bytes(1, number(1, kStamp) + bytes(2, reals(sent)) + bytes(4, reals(q)))).value_or(srf_engine::msgs::Imu{});
  };
  const auto pushed = read({0, -0.38, 0}, {0, 0, 0, 1});  // screen up
  CHECK_NEAR(0.38 * 9.80665, pushed.linear_acceleration.y, 1e-6);
  CHECK_NEAR(9.80665, pushed.linear_acceleration.z, 1e-6);
  CHECK_NEAR(0.0, pushed.linear_acceleration_covariance[0], 1e-12);
  const auto upright = read({0, 0, 0}, {half, 0, 0, half});  // standing on its bottom edge: y points up
  CHECK_NEAR(9.80665, upright.linear_acceleration.y, 1e-5);
  CHECK_NEAR(0.0, upright.linear_acceleration.z, 1e-5);
}

SRF_TEST(sensor_stream_images_and_points_are_decoded) {
  const auto color = parse(stream::parse_color, messages::color());
  CHECK(color.has_value());
  if (color) {
    CHECK_EQ(std::string("jpeg"), color->encoding);
    CHECK_EQ(640U, color->width);  // from the JPEG, not from the message
    CHECK_EQ(480U, color->height);
    CHECK_EQ(std::size_t{21}, color->data.size());
  }
  const auto depth = parse(stream::parse_depth, messages::depth());
  CHECK(depth.has_value());
  if (depth) {
    CHECK_EQ(std::string("16UC1"), depth->encoding);
    CHECK_EQ(std::string("phone_depth"), depth->header.frame_id);
    CHECK_EQ(4U, depth->width);
    CHECK_EQ(8U, depth->step);
    CHECK_EQ(std::size_t{24}, depth->data.size());
  }
  const auto cloud = parse(stream::parse_point_cloud, messages::point_cloud());
  CHECK(cloud.has_value());
  if (cloud) {
    CHECK_EQ(std::string("phone_points"), cloud->header.frame_id);
    CHECK_EQ(2U, cloud->width);
    CHECK_EQ(std::size_t{3}, cloud->fields.size());
    CHECK_EQ(std::string("z"), cloud->fields[2].name);
    CHECK_EQ(8U, cloud->fields[2].offset);
    CHECK(cloud->is_dense);
  }
}

SRF_TEST(sensor_stream_gps_is_decoded) {
  using srf_engine::msgs::NavSatFix;
  using srf_engine::msgs::NavSatStatus;
  const auto fix = parse(stream::parse_gps, messages::fix());
  CHECK(fix.has_value());
  if (fix) {
    CHECK_NEAR(5.0, fix->header.stamp, 1e-9);
    CHECK_EQ(std::string("gps"), fix->header.frame_id);
    CHECK_NEAR(45.5, fix->latitude, 1e-12);
    CHECK_NEAR(-10.25, fix->longitude, 1e-12);
    CHECK_NEAR(120.0, fix->altitude, 1e-12);
    CHECK_EQ(int{NavSatStatus::STATUS_FIX}, int{fix->status.status});  // 0 is left out
    CHECK_EQ(int{NavSatStatus::SERVICE_GPS}, int{fix->status.service});
    CHECK_EQ(int{NavSatFix::COVARIANCE_TYPE_DIAGONAL_KNOWN}, int{fix->position_covariance_type});
    CHECK_NEAR(9.0, fix->position_covariance[0], 1e-12);
    CHECK_NEAR(36.0, fix->position_covariance[8], 1e-12);
  }
  using namespace messages;
  const auto none = parse(stream::parse_gps, bytes(4, number(1, kStamp) + bytes(3, number(1, ~std::uint64_t{0})) + number(8, 2)));
  CHECK(none && none->status.status == NavSatStatus::STATUS_NO_FIX);                          // -1
  CHECK(none && none->position_covariance_type == NavSatFix::COVARIANCE_TYPE_UNKNOWN);        // it names a type and sends no numbers
  CHECK(!parse(stream::parse_gps, bytes(4, real(4, 45.0))));                                  // no timestamp
  CHECK(!parse(stream::parse_gps, bytes(4, number(1, kStamp) + real(4, 91.0))));              // not on Earth
  CHECK(!parse(stream::parse_gps, bytes(4, number(1, kStamp) + real(5, std::nan("")))));
  CHECK(!parse(stream::parse_gps, bytes(4, number(1, kStamp) + bytes(7, std::string(80, '\0')))));  // ten covariances
}

SRF_TEST(sensor_stream_refuses_cut_messages) {
  const auto all_cuts_refused = [](const auto& how, std::string whole) {
    for (std::size_t size = 0; size < whole.size(); ++size) CHECK(!parse(how, whole.substr(0, size)));
    whole.pop_back();  // now the message says its shorter length, and only the part inside is cut
    --whole[1];
    CHECK(!parse(how, whole));
  };
  all_cuts_refused(stream::parse_imu, messages::imu());
  all_cuts_refused(stream::parse_color, messages::color());
  all_cuts_refused(stream::parse_depth, messages::depth());
  all_cuts_refused(stream::parse_point_cloud, messages::point_cloud());
  CHECK(!parse(stream::parse_gps, messages::fix().substr(0, messages::fix().size() - 1)));
}

SRF_TEST(sensor_stream_refuses_sizes_that_do_not_fit_the_data) {
  using namespace messages;
  CHECK(!parse(stream::parse_imu, bytes(1, number(1, 0))));  // no timestamp
  CHECK(!parse(stream::parse_depth, depth(4, 3, 23)));
  CHECK(!parse(stream::parse_depth, depth(4, 3, 48)));  // 4 bytes a pixel
  CHECK(!parse(stream::parse_depth, depth(0, 3, 0)));
  CHECK(!parse(stream::parse_depth, depth((std::uint64_t{1} << 32) + 4, 3)));  // would wrap to 4 × 3
  CHECK(!parse(stream::parse_depth, depth(std::uint64_t{1} << 31, std::uint64_t{1} << 31, 0)));
  CHECK(!parse(stream::parse_point_cloud, point_cloud(3)));         // more points than a row holds
  CHECK(!parse(stream::parse_point_cloud, point_cloud(2, 9)));      // z ends outside the point
  CHECK(!parse(stream::parse_point_cloud, point_cloud(2, 8, 12)));  // a point is missing
  CHECK(!parse(stream::parse_color, bytes(2, number(1, kStamp) + bytes(5, "not a jpeg"))));
}

SRF_TEST(sensor_stream_color_of_the_points_is_read_as_ros_does) {
  using namespace messages;
  const std::string point = std::string(12, '\x01') + std::string("\x03\x02\x01\x00", 4);  // blue, green, red, as the app packs them
  const auto cloud = parse(stream::parse_point_cloud, bytes(5, number(1, kStamp) + number(3, 1) + number(4, 1) + point_field("x", 0) + point_field("y", 4) + point_field("z", 8) +
                                                                   point_field("rgb", 12, 6) + number(7, 16) + number(8, 16) + bytes(9, point)));
  std::vector<std::array<float, 3>> points;
  std::vector<std::array<std::uint8_t, 3>> colors;
  CHECK(cloud && srf_engine::read_cloud(*cloud, points, colors));
  CHECK(colors.size() == 1 && colors[0] == (std::array<std::uint8_t, 3>{1, 2, 3}));
}
