#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "srf_engine/msgs.hpp"

// The messages of the SensorStream app (protobuf: proto/sensor.proto of github.com/martijnhabers/sensorstream_driver).
// Pure functions. Lengths and sizes come from the phone and are checked: nullopt = broken bytes, a size that does not fit
// the data, or no timestamp. header.stamp is the phone's clock (s).
namespace iphone_srf::sensor_stream {

enum class Data { Imu, Color, Depth, PointCloud, Gps };

// What a message carries; nullopt = something this driver does not know
[[nodiscard]] std::optional<Data> kind_of(const std::uint8_t* data, std::size_t size);

// In ROS units (measured on a real iPhone): the app sends the acceleration in g, with the opposite sign and without gravity; here it is
// m/s² with gravity (+9.8 upwards at rest). Without an orientation gravity cannot be added: orientation_covariance[0] and
// linear_acceleration_covariance[0] are -1 then (ROS convention).
[[nodiscard]] std::optional<srf_engine::msgs::Imu> parse_imu(const std::uint8_t* data, std::size_t size);
// "jpeg"; width and height are read from the JPEG itself
[[nodiscard]] std::optional<srf_engine::msgs::Image> parse_color(const std::uint8_t* data, std::size_t size);
// "16UC1"
[[nodiscard]] std::optional<srf_engine::msgs::Image> parse_depth(const std::uint8_t* data, std::size_t size);
[[nodiscard]] std::optional<srf_engine::msgs::PointCloud2> parse_point_cloud(const std::uint8_t* data, std::size_t size);
// Status, covariance and its type as the phone sent them; without 9 usable covariances the type is COVARIANCE_TYPE_UNKNOWN.
// nullopt also for a place that is not on Earth
[[nodiscard]] std::optional<srf_engine::msgs::NavSatFix> parse_gps(const std::uint8_t* data, std::size_t size);

}  // namespace iphone_srf::sensor_stream
