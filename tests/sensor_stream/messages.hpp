#pragma once
// Builds SensorStream messages (protobuf) for the tests
#include <cstdint>
#include <cstring>
#include <string>

namespace messages {

inline std::string varint(std::uint64_t value) {
  std::string out;
  for (; value > 127; value >>= 7) out += static_cast<char>((value & 127) | 128);
  return out + static_cast<char>(value);
}
inline std::string number(int field, std::uint64_t value) { return varint(static_cast<std::uint64_t>(field) << 3) + varint(value); }
inline std::string bytes(int field, const std::string& body) { return varint(static_cast<std::uint64_t>(field) << 3 | 2) + varint(body.size()) + body; }
inline std::string real(int field, float value) {
  std::string out(4, '\0');
  std::memcpy(out.data(), &value, 4);
  return varint(static_cast<std::uint64_t>(field) << 3 | 5) + out;
}

inline constexpr std::uint64_t kStamp = 5'000'000'000;  // 5 s on the phone's clock

// acceleration z 9.5, angular velocity x 0.1 and z -1.5 (zeros are left out, as proto3 does), no orientation
inline std::string imu() { return bytes(1, number(1, kStamp) + bytes(2, real(3, 9.5F)) + bytes(3, real(1, 0.1F) + real(3, -1.5F))); }

// The start of a 640 × 480 JPEG: an APP0 segment, then the frame header. The message itself claims another size
inline std::string color() {
  const std::string jpeg("\xFF\xD8\xFF\xE0\x00\x04\x01\x02\xFF\xC0\x00\x0B\x08\x01\xE0\x02\x80\x01\x01\x11\x00", 21);
  return bytes(2, number(1, kStamp) + number(2, 9999) + number(3, 1) + bytes(4, "jpeg") + bytes(5, jpeg));
}

inline std::string depth(std::uint64_t width = 4, std::uint64_t height = 3, std::size_t size = 24) {
  return bytes(3, number(1, kStamp) + number(2, width) + number(3, height) + bytes(4, "16UC1") + bytes(5, std::string(size, '\x07')) + bytes(6, "phone_depth"));
}

inline std::string point_field(const std::string& name, std::uint64_t offset, std::uint64_t datatype = 7) {
  return bytes(5, bytes(1, name) + number(2, offset) + number(3, datatype) + number(4, 1));
}
// Two points x y z (float32)
inline std::string point_cloud(std::uint64_t width = 2, std::uint64_t z_offset = 8, std::size_t size = 24) {
  return bytes(5, number(1, kStamp) + bytes(2, "phone_points") + number(3, 1) + number(4, width) + point_field("x", 0) + point_field("y", 4) +
                      point_field("z", z_offset) + number(7, 12) + number(8, 24) + bytes(9, std::string(size, '\x01')) + number(10, 1));
}

inline std::string gps() { return bytes(4, number(1, kStamp)); }

}  // namespace messages
