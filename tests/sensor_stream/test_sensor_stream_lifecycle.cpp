// The state of SensorStreamNode follows the phone; a person's choice comes first
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/simulator/fake_usbmuxd.hpp"
#include "messages.hpp"
#include "srf_engine/context.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;

namespace {
template <typename Ready>
bool eventually(const Ready& ready, std::chrono::milliseconds limit = 8000ms) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (!ready() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(5ms);
  return ready();
}
template <typename Node>
bool state(const Node& node, const std::string& label) {
  return eventually([&] { return node.get_current_state().label == label; });
}

struct Phone {  // sends one message on each connection, then only heartbeats
  std::atomic<bool> plugged{true};
  std::atomic<int> connections{0}, open{0};
  iphone_srf::simulator::FakeUsbmuxd usbmuxd{[this](const iphone_srf::simulator::FakeUsbmuxd::Connection& connection, int) {
    if (!plugged) return;
    ++connections, ++open;
    bool alive = connection.send(messages::frame(messages::imu()));
    while (alive && plugged && !connection.done()) {
      std::this_thread::sleep_for(20ms);
      alive = connection.send(messages::heartbeat());
    }
    --open;
  }};
};
}  // namespace

SRF_TEST(sensor_stream_node_is_active_while_the_phone_is_there) {
  Phone phone;
  phone.plugged = false;
  srf_engine::Context context;
  std::atomic<int> imus{0}, touches{0};
  const auto touched = context.topics().subscribe<srf_engine::msgs::String>("touch", [&](const srf_engine::msgs::String&) { ++touches; });
  const auto subscription = context.topics().subscribe<srf_engine::msgs::Imu>("imu/data", [&](const srf_engine::msgs::Imu&) { ++imus; });
  {
    iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", phone.usbmuxd.path}, {"enable_touch", true}});
    CHECK(eventually([&] { return touches > 2; }));  // a viewer needs no phone to touch
    CHECK_EQ(std::string("inactive"), node.get_current_state().label);
    CHECK(!node.state_reason().empty());
    phone.plugged = true;
    CHECK(state(node, "active"));
    CHECK(eventually([&] { return imus == 1; }));  // the first message is not lost
    phone.plugged = false;
    CHECK(state(node, "inactive"));
    CHECK(node.state_reason().find("closed the connection") != std::string::npos);
    CHECK_EQ(1, static_cast<int>(node.diagnostic_status().level));
    phone.plugged = true;
    CHECK(state(node, "active"));
    CHECK(eventually([&] { return imus == 2; }));

    CHECK(node.deactivate("not needed"));
    const int before = phone.connections;
    phone.plugged = false;
    CHECK(eventually([&] { return phone.open == 0; }));
    phone.plugged = true;
    CHECK(eventually([&] { return phone.connections > before; }));  // it still looks for the phone
    std::this_thread::sleep_for(300ms);
    CHECK_EQ(std::string("inactive"), node.get_current_state().label);
    CHECK_EQ(std::string("not needed"), node.state_reason());
    CHECK_EQ(2, imus.load());
    const int touches_before = touches;
    std::this_thread::sleep_for(200ms);
    CHECK_EQ(touches_before, touches.load());
    CHECK(node.activate());

    CHECK(node.deactivate() && node.cleanup());
    CHECK(eventually([&] { return phone.open == 0; }));  // the connection is closed
    CHECK(node.configure());
    (void)node.activate();  // active when the data comes
    CHECK(state(node, "active"));
    CHECK(eventually([&] { return imus == 3; }));
  }
  CHECK(eventually([&] { return phone.open == 0; }));
}
