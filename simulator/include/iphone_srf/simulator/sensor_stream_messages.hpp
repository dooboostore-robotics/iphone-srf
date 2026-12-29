#pragma once
// What the SensorStream app sends: protobuf messages in PeerTalk frames (the other direction of sensor_stream_protocol.hpp)
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace iphone_srf::simulator::sensor_stream {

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
// Vector3 / Quaternion. Zeros are left out, as proto3 does
template <std::size_t N>
std::string reals(const std::array<double, N>& values) {
  std::string out;
  for (std::size_t i = 0; i < N; ++i) {
    if (const auto value = static_cast<float>(values[i]); value != 0.0F) out += real(static_cast<int>(i) + 1, value);
  }
  return out;
}
// stamp: ns, the phone's clock. orientation: x y z w
inline std::string imu(std::uint64_t stamp, const std::array<double, 3>& acceleration, const std::array<double, 3>& angular_velocity,
                       const std::array<double, 4>& orientation) {
  return bytes(1, number(1, stamp) + bytes(2, reals(acceleration)) + bytes(3, reals(angular_velocity)) + bytes(4, reals(orientation)));
}

inline std::string raw(double value) {
  std::string out(8, '\0');
  std::memcpy(out.data(), &value, 8);
  return out;
}
inline std::string real(int field, double value) { return varint(static_cast<std::uint64_t>(field) << 3 | 1) + raw(value); }
// stamp: ns, the phone's clock. place: latitude, longitude (degrees), altitude (m). error: σ across and up (m)
inline std::string gps(std::uint64_t stamp, const std::array<double, 3>& place, const std::array<double, 2>& error) {
  std::string covariance;
  for (int i = 0; i < 9; ++i) covariance += raw(i == 0 || i == 4 ? error[0] * error[0] : i == 8 ? error[1] * error[1] : 0.0);
  return bytes(4, number(1, stamp) + bytes(2, "gps") + bytes(3, number(2, 1)) + real(4, place[0]) + real(5, place[1]) + real(6, place[2]) + bytes(7, covariance) + number(8, 2));
}

inline std::string big_endian(std::size_t v) { return {static_cast<char>(v >> 24), static_cast<char>(v >> 16), static_cast<char>(v >> 8), static_cast<char>(v)}; }
// One message in its PeerTalk frame (type 200)
inline std::string frame(const std::string& message) {
  return big_endian(1) + big_endian(200) + big_endian(0) + big_endian(message.size() + 4) + big_endian(message.size()) + message;
}
// The same message as it comes over Wi-Fi, cut into chunks of at most `most` bytes
inline std::vector<std::string> chunks(std::uint32_t id, const std::string& message, std::size_t most) {
  std::vector<std::string> out;
  for (std::size_t at = 0; at < message.size(); at += most) {
    const std::string piece = message.substr(at, most);
    out.push_back(big_endian(id) + big_endian(out.size()) + std::string(1, at + most >= message.size() ? '\1' : '\0') + big_endian(piece.size()) + piece);
  }
  return out;
}
inline std::string heartbeat() { return big_endian(1) + big_endian(201) + big_endian(0) + big_endian(0); }

}  // namespace iphone_srf::simulator::sensor_stream
