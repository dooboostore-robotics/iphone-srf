// SensorStreamNode over Wi-Fi: this test plays the phone, which connects to the node
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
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

SRF_TEST(sensor_stream_node_hangs_up_on_unfinished_messages_without_end) {
  const int port = free_port();
  srf_engine::Context context;
  iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"connection", std::string("wifi")}, {"wifi_port", std::int64_t{port}}});
  const Phone phone(port);
  const auto big = [](std::uint32_t value) { return std::string{static_cast<char>(value >> 24), static_cast<char>(value >> 16), static_cast<char>(value >> 8), static_cast<char>(value)}; };
  const std::string part(16U << 20U, '\0');
  bool open = true;
  std::size_t sent = 0;
  for (std::uint32_t id = 0; open && id < 32; ++id) {  // the first chunk of one message after the other, none ends
    const std::string chunk = big(id) + big(0) + '\0' + big(static_cast<std::uint32_t>(part.size())) + part;
    for (std::size_t at = 0; open && at < chunk.size();) {
      const auto n = ::send(phone.fd, chunk.data() + at, chunk.size() - at, MSG_NOSIGNAL);
      if (n > 0) at += static_cast<std::size_t>(n), sent += static_cast<std::size_t>(n);
      else open = false;
    }
  }
  CHECK(!open && sent < (100U << 20U));
}

// On a real iPhone the connection comes first and Start Streaming later; the app does not connect again when it is hung up on
SRF_TEST(wifi_port_keeps_a_quiet_phone_until_another_connection_comes) {
  std::atomic<int> sessions{0}, bytes{0};
  iphone_srf::WifiPort port(0);
  port.start([&] {
    ++sessions;
    char byte = 0;
    while (port.read(&byte, 1)) ++bytes;
    return std::string(iphone_srf::PhonePort::kEnded);
  });
  const auto wait = [](const auto& ready) {
    for (int i = 0; i < 2000 && !ready(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return ready();
  };
  CHECK(wait([&] { return port.port() != 0; }));
  const Phone quiet(port.port());
  CHECK(wait([&] { return sessions == 1; }));
  std::this_thread::sleep_for(std::chrono::milliseconds(3500));  // longer than the 3 s after which the cable is given up
  quiet.send("a");
  CHECK(wait([&] { return bytes == 1; }));
  CHECK_EQ(1, sessions.load());
  const Phone again(port.port());
  again.send("b");
  std::this_thread::sleep_for(std::chrono::seconds(1));  // a short gap is no reason to give way
  quiet.send("a");
  CHECK(wait([&] { return bytes == 2; }));
  CHECK_EQ(1, sessions.load());
  CHECK(wait([&] { return bytes == 3 && sessions == 2; }));
}

SRF_TEST(sensor_stream_node_keeps_two_phones_apart_by_their_prefix) {
  srf_engine::Context context;
  std::mutex mutex;
  std::map<std::string, std::string> frames;  // topic → frame
  std::map<std::string, std::string> connections;  // status name → connection
  const auto imu = [&](const std::string& topic) {
    return context.topics().subscribe<msgs::Imu>(topic, [&, topic](const msgs::Imu& m) {
      const std::lock_guard<std::mutex> lock(mutex);
      frames[topic] = m.header.frame_id;
    });
  };
  const auto depth = [&](const std::string& topic) {
    return context.topics().subscribe<msgs::Image>(topic, [&, topic](const msgs::Image& m) {
      const std::lock_guard<std::mutex> lock(mutex);
      frames[topic] = m.header.frame_id;
    });
  };
  const auto plain_imu = imu("imu/data"), left_imu = imu("left/imu/data"), right_imu = imu("right/imu/data");
  const auto left_depth = depth("left/depth_image"), right_depth = depth("right/depth_image");
  const auto health = context.topics().subscribe<msgs::DiagnosticArray>("diagnostics", [&](const msgs::DiagnosticArray& m) {
    const std::lock_guard<std::mutex> lock(mutex);
    for (const auto& status : m.status)
      for (const auto& entry : status.values)
        if (entry.key == "connection") connections[status.name] = entry.value;
  });
  const auto wait = [&](const auto& ready) {
    for (int i = 0; i < 1000; ++i, std::this_thread::sleep_for(std::chrono::milliseconds(5))) {
      const std::lock_guard<std::mutex> lock(mutex);
      if (ready()) return true;
    }
    return false;
  };
  const int left_port = free_port(), right_port = free_port();
  CHECK(left_port != right_port);
  const auto parameters = [](const std::string& prefix, int port) {
    return std::map<std::string, srf_engine::ParamValue>{{"prefix", prefix}, {"connection", std::string("wifi")}, {"wifi_port", std::int64_t{port}}, {"enable_depth", true}, {"diagnostics_period", 0.05}};
  };
  const iphone_srf::SensorStreamNode left(context, "left/sensor_stream", parameters("left", left_port)), right(context, "right/sensor_stream", parameters("right", right_port));
  const Phone left_phone(left_port), right_phone(right_port);
  left_phone.send(messages::chunks(1, messages::imu(), 1000)[0]);
  right_phone.send(messages::chunks(1, messages::depth(), 1000)[0]);
  CHECK(wait([&] { return frames.size() == 2 && connections.size() == 2; }));
  const std::lock_guard<std::mutex> lock(mutex);
  CHECK_EQ(std::string("left_imu_link"), frames["left/imu/data"]);
  CHECK_EQ(std::string("right_phone_depth"), frames["right/depth_image"]);
  CHECK_EQ(std::size_t{2}, frames.size());  // nothing under another name
  CHECK_EQ("wifi " + std::to_string(left_port), connections["left"]);
  CHECK_EQ("wifi " + std::to_string(right_port), connections["right"]);
}

SRF_TEST(sensor_stream_node_refuses_a_prefix_that_makes_no_topic) {
  srf_engine::Context context;
  for (const std::string prefix : {"/left", "left/", "left phone"}) {
    bool refused = false;
    try {
      iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"prefix", prefix}});
    } catch (const std::exception&) {
      refused = true;
    }
    CHECK(refused);
  }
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
