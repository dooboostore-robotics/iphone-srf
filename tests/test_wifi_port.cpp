// SensorStreamNode over Wi-Fi: this test plays the phone, which connects to the node
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/wifi_port.hpp"
#include "sensor_stream/messages.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "test_framework.hpp"

namespace {
namespace msgs = srf_engine::msgs;

struct Phone {
  int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  explicit Phone(int port) {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    for (int i = 0; i < 400 && ::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0; ++i) {
      ::close(fd), fd = ::socket(AF_INET, SOCK_STREAM, 0);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  ~Phone() { ::close(fd); }
  Phone(const Phone&) = delete;
  Phone& operator=(const Phone&) = delete;
  void send(const std::string& bytes) const {
    for (const char byte : bytes) CHECK_EQ(ssize_t{1}, ::send(fd, &byte, 1, 0));
  }
};

int free_port() {
  iphone_srf::WifiPort probe(0);
  probe.start([] { return std::string(); });
  for (int i = 0; i < 400 && probe.port() == 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  return probe.port();
}

struct Seen {
  std::mutex mutex;
  int imus = 0;
  std::optional<msgs::Image> depth;
  std::string health;
  template <typename Ready>
  bool wait(const Ready& ready) {
    for (int i = 0; i < 1000; ++i) {
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (ready()) return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
  }
};
}  // namespace

SRF_TEST(sensor_stream_node_puts_chunks_together_over_wifi_and_takes_the_phone_back) {
  const int port = free_port();
  CHECK(port > 0);
  srf_engine::Context context;
  Seen seen;
  const auto imu = context.topics().subscribe<msgs::Imu>("imu/data", [&seen](const msgs::Imu&) {
    std::lock_guard<std::mutex> lock(seen.mutex);
    ++seen.imus;
  });
  const auto depth = context.topics().subscribe<msgs::Image>("depth_image", [&seen](const msgs::Image& m) {
    std::lock_guard<std::mutex> lock(seen.mutex);
    seen.depth = m;
  });
  const auto health = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [&seen](const msgs::DiagnosticArray& m) {
    std::lock_guard<std::mutex> lock(seen.mutex);
    if (!m.status.empty()) seen.health = m.status[0].message;
  });
  iphone_srf::SensorStreamNode node(context, "sensor_stream",
                                    {{"connection", std::string("wifi")}, {"wifi_port", std::int64_t{port}}, {"enable_depth", true}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}});
  CHECK(seen.wait([&] { return seen.health.find("port " + std::to_string(port)) != std::string::npos; }));  // says what to type into the app

  const auto image = messages::chunks(7, messages::depth(), 10), motion = messages::chunks(8, messages::imu(), 1000);
  CHECK(image.size() > 3 && motion.size() == 1);
  {
    const Phone phone(port);
    phone.send(image[0] + motion[0]);  // an IMU message between the chunks of an image
    for (std::size_t i = 1; i < image.size(); ++i) phone.send(image[i]);
    CHECK(seen.wait([&] { return seen.imus == 1 && seen.depth; }));
    // the middle of a message that never began: not this app, or bytes were lost. All at once: the node hangs up at the first wrong byte
    CHECK_EQ(static_cast<ssize_t>(image[1].size()), ::send(phone.fd, image[1].data(), image[1].size(), 0));
    CHECK(seen.wait([&] { return seen.health.find("unknown data") != std::string::npos || seen.health.find("waiting for the iPhone") != std::string::npos; }));
  }
  {
    std::lock_guard<std::mutex> lock(seen.mutex);
    CHECK(seen.depth && seen.depth->width == 4 && seen.depth->height == 3 && seen.depth->data == std::vector<std::uint8_t>(24, 7));
  }
  const Phone again(port);
  again.send(motion[0]);
  CHECK(seen.wait([&] { return seen.imus == 2; }));
}

SRF_TEST(sensor_stream_node_wants_usb_or_wifi) {
  srf_engine::Context context;
  bool refused = false;
  try {
    iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"connection", std::string("bluetooth")}});
  } catch (const std::invalid_argument&) {
    refused = true;
  }
  CHECK(refused);
}
