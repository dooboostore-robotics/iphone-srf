#include "iphone_srf/nodes/sensor_stream/sensor_stream_protocol.hpp"

#include "srf_engine/math.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace iphone_srf::sensor_stream {

namespace msgs = srf_engine::msgs;

namespace {

bool read_varint(const std::uint8_t*& at, const std::uint8_t* end, std::uint64_t& value) {
  value = 0;
  for (int shift = 0; at < end && shift < 64; shift += 7) {
    const std::uint8_t byte = *at++;
    value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
    if ((byte & 0x80) == 0) return true;
  }
  return false;
}

// Walks the fields of one protobuf message: visit(field, number, body, length) — body is null for plain numbers.
template <typename Visit>
bool for_each_field(const std::uint8_t* at, std::size_t size, const Visit& visit) {
  const std::uint8_t* const end = at + size;
  while (at < end) {
    std::uint64_t key = 0;
    std::uint64_t value = 0;
    if (!read_varint(at, end, key)) return false;
    const std::uint8_t* body = nullptr;
    std::size_t length = 0;
    switch (key & 7) {
      case 0:
        if (!read_varint(at, end, value)) return false;
        break;
      case 1:
      case 5:
        length = (key & 7) == 1 ? 8 : 4;
        if (static_cast<std::size_t>(end - at) < length) return false;
        for (std::size_t i = 0; i < length; ++i) value |= static_cast<std::uint64_t>(at[i]) << (8 * i);
        at += length;
        break;
      case 2:
        if (!read_varint(at, end, value) || value > static_cast<std::uint64_t>(end - at)) return false;
        body = at;
        length = static_cast<std::size_t>(value);
        at += length;
        break;
      default:
        return false;
    }
    if (!visit(key >> 3, value, body, length)) return false;
  }
  return true;
}

// Calls visit for the fields of the last message with that number inside a SensorMessage. false = broken, or not there
template <typename Visit>
bool for_each_field_of(std::uint64_t number, const std::uint8_t* data, std::size_t size, const Visit& visit) {
  bool found = false;
  return for_each_field(data, size, [&](std::uint64_t field, std::uint64_t, const std::uint8_t* body, std::size_t length) {
    if (field != number || body == nullptr) return true;
    found = true;
    return for_each_field(body, length, visit);
  }) && found;
}

// Vector3 / Quaternion: float fields 1, 2, 3 (, 4). proto3 leaves zeros out.
template <std::size_t N>
bool read_floats(const std::uint8_t* at, std::size_t size, const std::array<double*, N>& out) {
  for (double* number : out) *number = 0.0;
  return for_each_field(at, size, [&out](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t) {
    if (field < 1 || field > N || body != nullptr) return true;
    const auto bits = static_cast<std::uint32_t>(value);
    float number = 0.0F;
    std::memcpy(&number, &bits, sizeof(number));
    *out[static_cast<std::size_t>(field - 1)] = static_cast<double>(number);
    return true;
  });
}

bool read_u32(std::uint64_t value, std::uint32_t& out) {
  out = static_cast<std::uint32_t>(value);
  return value <= std::numeric_limits<std::uint32_t>::max();
}

double seconds(std::uint64_t nanoseconds) { return static_cast<double>(nanoseconds) * 1e-9; }

std::string text(const std::uint8_t* body, std::size_t length) { return {reinterpret_cast<const char*>(body), length}; }

// Finds the frame header of a JPEG (its real width and height)
bool read_jpeg_size(const std::vector<std::uint8_t>& jpeg, std::uint32_t& width, std::uint32_t& height) {
  const auto big = [&jpeg](std::size_t at) { return static_cast<std::uint32_t>(jpeg[at] << 8 | jpeg[at + 1]); };
  if (jpeg.size() < 4 || big(0) != 0xFFD8) return false;
  for (std::size_t at = 2; at + 9 <= jpeg.size() && jpeg[at] == 0xFF;) {
    const std::uint8_t marker = jpeg[at + 1];
    if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
      height = big(at + 5);
      width = big(at + 7);
      return width > 0 && height > 0;
    }
    at += marker == 0xFF ? 1 : 2 + big(at + 2);
  }
  return false;
}

std::uint32_t bytes_of(std::uint8_t datatype) {  // sensor_msgs/PointField, 0 = unknown
  constexpr std::array<std::uint32_t, 9> kBytes{0, 1, 1, 2, 2, 4, 4, 4, 8};
  return datatype < kBytes.size() ? kBytes[datatype] : 0;
}

bool read_point_field(const std::uint8_t* at, std::size_t size, msgs::PointField& out) {
  const bool whole = for_each_field(at, size, [&out](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    if (field == 1 && body != nullptr) out.name = text(body, length);
    if (field == 2 && body == nullptr) return read_u32(value, out.offset);
    if (field == 3 && body == nullptr) out.datatype = value <= msgs::PointField::FLOAT64 ? static_cast<std::uint8_t>(value) : std::uint8_t{0};
    if (field == 4 && body == nullptr) return read_u32(value, out.count);
    return true;
  });
  // The app calls its packed color UINT32. In ROS "rgb" is the same 4 bytes called FLOAT32, and readers that check would see no color
  if (out.name == "rgb" && out.datatype == msgs::PointField::UINT32) out.datatype = msgs::PointField::FLOAT32;
  return whole;
}

bool fits(const msgs::PointCloud2& cloud) {
  const std::uint64_t step = cloud.point_step;
  for (const auto& field : cloud.fields) {
    if (bytes_of(field.datatype) == 0 || field.offset + std::uint64_t{field.count} * bytes_of(field.datatype) > step) return false;
  }
  return step > 0 && cloud.row_step >= cloud.width * step && cloud.data.size() == std::uint64_t{cloud.row_step} * cloud.height;
}

}  // namespace

std::optional<Data> kind_of(const std::uint8_t* data, std::size_t size) {
  std::uint64_t key = 0;
  if (!read_varint(data, data + size, key)) return std::nullopt;
  switch (key >> 3) {
    case 1: return Data::Imu;
    case 2: return Data::Color;
    case 3: return Data::Depth;
    case 4: return Data::Gps;
    case 5: return Data::PointCloud;
    default: return std::nullopt;
  }
}

std::optional<msgs::Imu> parse_imu(const std::uint8_t* data, std::size_t size) {
  msgs::Imu imu;
  imu.orientation.w = 1.0;
  imu.orientation_covariance[0] = -1.0;
  msgs::Vector3 sent;  // Core Motion's userAcceleration: in g, opposite in sign to ROS, without gravity
  const bool whole = for_each_field_of(1, data, size, [&imu, &sent](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    if (field == 1 && body == nullptr) imu.header.stamp = seconds(value);
    if (body == nullptr) return true;
    auto& w = imu.angular_velocity;
    auto& q = imu.orientation;
    if (field == 2) return read_floats<3>(body, length, {&sent.x, &sent.y, &sent.z});
    if (field == 3) return read_floats<3>(body, length, {&w.x, &w.y, &w.z});
    if (field == 4) {
      imu.orientation_covariance[0] = 0.0;
      return read_floats<4>(body, length, {&q.x, &q.y, &q.z, &q.w});
    }
    return true;
  });
  constexpr double kG = 9.80665;  // m/s²
  msgs::Vector3 gravity;          // what an accelerometer at rest reads: +g upwards (REP 145)
  if (imu.orientation_covariance[0] < 0.0) {
    imu.linear_acceleration_covariance[0] = -1.0;  // which way is up is not known: gravity stays out
  } else {
    gravity = srf_engine::math::rotate(srf_engine::math::conjugate(imu.orientation), {0.0, 0.0, kG});
  }
  imu.linear_acceleration = {gravity.x - kG * sent.x, gravity.y - kG * sent.y, gravity.z - kG * sent.z};
  return whole && imu.header.stamp > 0.0 ? std::optional(imu) : std::nullopt;
}

std::optional<msgs::Image> parse_color(const std::uint8_t* data, std::size_t size) {
  msgs::Image image;
  image.header.frame_id = "color_image";  // the app's ROS 2 driver writes this name, whatever the phone sends
  image.encoding = "jpeg";
  const bool whole = for_each_field_of(2, data, size, [&image](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    if (field == 1 && body == nullptr) image.header.stamp = seconds(value);
    if (field == 5 && body != nullptr) image.data.assign(body, body + length);
    return true;
  });
  if (!whole || image.header.stamp <= 0.0 || !read_jpeg_size(image.data, image.width, image.height)) return std::nullopt;
  return image;
}

std::optional<msgs::Image> parse_depth(const std::uint8_t* data, std::size_t size) {
  msgs::Image image;
  image.encoding = "16UC1";
  const bool whole = for_each_field_of(3, data, size, [&image](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    if (field == 1 && body == nullptr) image.header.stamp = seconds(value);
    if (field == 2 && body == nullptr) return read_u32(value, image.width);
    if (field == 3 && body == nullptr) return read_u32(value, image.height);
    if (field == 5 && body != nullptr) image.data.assign(body, body + length);
    if (field == 6 && body != nullptr) image.header.frame_id = text(body, length);
    return true;
  });
  const std::uint64_t pixels = std::uint64_t{image.width} * image.height;
  if (!whole || image.header.stamp <= 0.0 || pixels == 0 || image.data.size() % 2 != 0 || image.data.size() / 2 != pixels) return std::nullopt;
  image.step = image.width * 2;
  return image;
}

std::optional<msgs::PointCloud2> parse_point_cloud(const std::uint8_t* data, std::size_t size) {
  msgs::PointCloud2 cloud;
  cloud.height = 0;  // proto3 leaves zeros out
  const bool whole = for_each_field_of(5, data, size, [&cloud](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    if (body == nullptr) {
      switch (field) {
        case 1: cloud.header.stamp = seconds(value); return true;
        case 3: return read_u32(value, cloud.height);
        case 4: return read_u32(value, cloud.width);
        case 6: cloud.is_bigendian = value != 0; return true;
        case 7: return read_u32(value, cloud.point_step);
        case 8: return read_u32(value, cloud.row_step);
        case 10: cloud.is_dense = value != 0; return true;
        default: return true;
      }
    }
    if (field == 2) cloud.header.frame_id = text(body, length);
    if (field == 5) return read_point_field(body, length, cloud.fields.emplace_back());
    if (field == 9) cloud.data.assign(body, body + length);
    return true;
  });
  return whole && cloud.header.stamp > 0.0 && fits(cloud) ? std::optional(std::move(cloud)) : std::nullopt;
}

std::optional<msgs::NavSatFix> parse_gps(const std::uint8_t* data, std::size_t size) {
  msgs::NavSatFix fix;
  fix.status.status = msgs::NavSatStatus::STATUS_FIX;  // = 0, which proto3 leaves out
  std::vector<double> covariance;
  std::uint64_t type = 0;
  const bool whole = for_each_field_of(4, data, size, [&](std::uint64_t field, std::uint64_t value, const std::uint8_t* body, std::size_t length) {
    switch (field) {
      case 1: if (body == nullptr) fix.header.stamp = seconds(value); return true;
      case 2: if (body != nullptr) fix.header.frame_id = text(body, length); return true;
      case 3:
        return body == nullptr || for_each_field(body, length, [&fix](std::uint64_t part, std::uint64_t number, const std::uint8_t* inner, std::size_t) {
          if (inner != nullptr) return true;
          if (part == 1) fix.status.status = static_cast<std::int8_t>(number);  // negative numbers come as 64 bits
          if (part == 2) fix.status.service = static_cast<std::uint16_t>(number);
          return true;
        });
      case 4: if (body == nullptr) fix.latitude = std::bit_cast<double>(value); return true;
      case 5: if (body == nullptr) fix.longitude = std::bit_cast<double>(value); return true;
      case 6: if (body == nullptr) fix.altitude = std::bit_cast<double>(value); return true;
      case 7:  // all in one piece, or one by one
        if (body == nullptr) {
          covariance.push_back(std::bit_cast<double>(value));
        } else {
          for (std::size_t at = 0; at + 8 <= length; at += 8) std::memcpy(&covariance.emplace_back(), body + at, 8);
        }
        return covariance.size() <= fix.position_covariance.size();
      case 8: if (body == nullptr) type = value; return true;
      default: return true;
    }
  });
  if (!whole || fix.header.stamp <= 0.0 || !(std::abs(fix.latitude) <= 90.0) || !(std::abs(fix.longitude) <= 180.0)) return std::nullopt;
  const auto usable = [](double v) { return std::isfinite(v); };
  if (covariance.size() == fix.position_covariance.size() && std::all_of(covariance.begin(), covariance.end(), usable) && type <= msgs::NavSatFix::COVARIANCE_TYPE_KNOWN) {
    std::copy(covariance.begin(), covariance.end(), fix.position_covariance.begin());
    fix.position_covariance_type = static_cast<std::uint8_t>(type);
  }
  return fix;
}

}  // namespace iphone_srf::sensor_stream
