#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>

#include "iphone_srf/nodes/sensor_stream/sensor_stream_node.hpp"
#include "iphone_srf/simulator/fake_usbmuxd.hpp"
#include "messages.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "test_framework.hpp"

namespace msgs = srf_engine::msgs;

namespace {

using iphone_srf::simulator::FakeUsbmuxd;
using messages::frame;
const std::string kHeartbeat = messages::heartbeat();

// An app that sends these bytes, one by one, and then `repeat` again and again: a real phone is never silent
FakeUsbmuxd::App play(std::string first, std::string repeat) {
  return [first = std::move(first), repeat = std::move(repeat)](const FakeUsbmuxd::Connection& connection, int number) {
    if (number > 0) return connection.hold();  // only the first connection gets data: a reconnect would stay silent
    for (const char byte : first) {
      if (!connection.send(std::string(1, byte))) return;
    }
    while (!connection.done() && connection.send(repeat)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  };
}

struct Seen {
  std::mutex mutex;
  std::optional<msgs::Imu> imu;
  std::map<std::string, msgs::Image> images;  // by topic
  std::optional<msgs::PointCloud2> cloud;
  std::optional<msgs::NavSatFix> gps;
  std::string health;            // the latest
  std::set<std::string> healths;  // all so far
  std::map<std::string, std::string> values;
};

// true as soon as all of it was seen together; what comes after that does not matter
template <typename Ready>
bool wait_for(Seen& seen, const Ready& ready) {
  for (int i = 0; i < 4000; ++i) {
    {
      std::lock_guard<std::mutex> lock(seen.mutex);
      if (ready()) return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return false;
}

// Subscribes to everything the node can publish, while it runs
struct Watch {
  Watch(srf_engine::Context& context, Seen& seen) {
    auto& topics = context.topics();
    imu = topics.subscribe<msgs::Imu>("imu/data", [&seen](const msgs::Imu& m) {
      std::lock_guard<std::mutex> lock(seen.mutex);
      seen.imu = m;
    });
    const auto keep = [&seen](const std::string& topic) {
      return [&seen, topic](const msgs::Image& m) {
        std::lock_guard<std::mutex> lock(seen.mutex);
        seen.images[topic] = m;
      };
    };
    color = topics.subscribe<msgs::Image>("color_image/compressed", keep("color"));
    depth = topics.subscribe<msgs::Image>("depth_image", keep("depth"));
    cloud = topics.subscribe<msgs::PointCloud2>("pointcloud", [&seen](const msgs::PointCloud2& m) {
      std::lock_guard<std::mutex> lock(seen.mutex);
      seen.cloud = m;
    });
    gps = topics.subscribe<msgs::NavSatFix>("gps/fix", [&seen](const msgs::NavSatFix& m) {
      std::lock_guard<std::mutex> lock(seen.mutex);
      seen.gps = m;
    });
    health = topics.subscribe<msgs::DiagnosticArray>("diagnostics", [&seen](const msgs::DiagnosticArray& m) {
      std::lock_guard<std::mutex> lock(seen.mutex);
      for (const auto& status : m.status) {
        if (status.name != "iPhone" || status.message == srf_engine::DIAGNOSTIC_OFF) continue;  // off = the node has ended: keep what it said before
        seen.health = status.message;
        seen.healths.insert(status.message);
        seen.values.clear();
        for (const auto& entry : status.values) seen.values[entry.key] = entry.value;
      }
    });
  }
  srf_engine::Subscription<msgs::Imu> imu;
  srf_engine::Subscription<msgs::Image> color, depth;
  srf_engine::Subscription<msgs::PointCloud2> cloud;
  srf_engine::Subscription<msgs::NavSatFix> gps;
  srf_engine::Subscription<msgs::DiagnosticArray> health;
};

const std::string kEverything = kHeartbeat + frame(messages::imu()) + frame(messages::color()) + frame(messages::fix()) + frame(messages::depth()) +
                                frame(messages::point_cloud()) + frame(messages::imu());

}  // namespace

SRF_TEST(sensor_stream_node_publishes_the_imu_and_nothing_else_by_default) {
  FakeUsbmuxd usbmuxd(play(kEverything, kEverything));
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  {
    iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}});
    CHECK(wait_for(seen, [&] { return seen.imu && seen.health == "ok" && seen.values["depth_rate"] == "off" && !seen.values["clock_offset"].empty(); }));
  }
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK(seen.images.empty());
  CHECK(!seen.cloud);
  CHECK(!seen.gps);  // where somebody is goes out only when asked for
  CHECK_EQ(std::string("off"), seen.values["gps_rate"]);
  if (!seen.imu) return;
  CHECK_EQ(std::string("imu_link"), seen.imu->header.frame_id);
  CHECK_NEAR(-1.5, seen.imu->angular_velocity.z, 1e-6);
  CHECK(std::abs(seen.imu->header.stamp - context.now()) < 60.0);  // this computer's clock, not the phone's (5 s)
}

SRF_TEST(sensor_stream_node_publishes_what_is_enabled) {
  FakeUsbmuxd usbmuxd(play(kEverything, kEverything));
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  {
    iphone_srf::SensorStreamNode node(context, "sensor_stream",
                                      {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}, {"enable_imu", false},
                                       {"enable_color", true}, {"enable_depth", true}, {"enable_pointcloud", true}, {"enable_gps", true}});
    CHECK(wait_for(seen, [&] {
      return seen.images.size() == 2 && seen.cloud && seen.gps && seen.health == "ok" && seen.values["imu_rate"] == "off" && seen.values["depth_rate"] != "off";
    }));
  }
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK(!seen.imu);
  CHECK_EQ(640U, seen.images["color"].width);
  CHECK_EQ(4U, seen.images["depth"].width);
  CHECK_EQ(std::string("phone_depth"), seen.images["depth"].header.frame_id);  // without a prefix: as the app names it
  CHECK(std::abs(seen.images["depth"].header.stamp - context.now()) < 60.0);
  CHECK(seen.cloud && seen.cloud->width == 2);
  CHECK(seen.gps && seen.gps->latitude == 45.5 && std::abs(seen.gps->header.stamp - context.now()) < 60.0);
}

SRF_TEST(sensor_stream_node_switches_topics_while_it_runs) {
  const std::string both = frame(messages::imu()) + frame(messages::depth());
  FakeUsbmuxd usbmuxd(play(both, both));
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}});
  const auto enable = [&context](const std::string& name, bool on) {
    using namespace msgs::rcl_interfaces;
    SetParametersRequest request;
    request.parameters.push_back({name, srf_engine::parameter_value_message(on)});
    const auto response = context.services().call<SetParametersRequest, SetParametersResponse>("sensor_stream/set_parameters", request);
    CHECK(response.results.size() == 1 && response.results[0].successful);
  };
  const auto quiet = [&seen] {  // nothing but diagnostics for 100 ms; what was on its way may still come before that
    for (int i = 0; i < 20; ++i) {
      {
        std::lock_guard<std::mutex> lock(seen.mutex);
        seen.imu.reset();
        seen.images.clear();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      std::lock_guard<std::mutex> lock(seen.mutex);
      if (!seen.imu && seen.images.empty()) return true;
    }
    return false;
  };
  CHECK(wait_for(seen, [&] { return seen.imu && seen.health == "ok"; }));
  enable("enable_imu", false);
  CHECK(quiet());
  CHECK(wait_for(seen, [&] { return seen.health == "connected, everything is off" && seen.values["imu_rate"] == "off"; }));
  enable("enable_depth", true);
  CHECK(wait_for(seen, [&] { return seen.images.count("depth") == 1 && seen.health == "ok" && !seen.imu; }));
  enable("enable_depth", false);
  CHECK(quiet());
  enable("enable_imu", true);
  CHECK(wait_for(seen, [&] { return seen.imu && seen.images.empty(); }));
}

SRF_TEST(sensor_stream_node_names_what_is_missing_and_counts_bad_messages) {
  FakeUsbmuxd usbmuxd(play(frame(messages::imu()) + frame(messages::depth(4, 3, 48)), kHeartbeat));
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  {
    iphone_srf::SensorStreamNode node(
        context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}, {"enable_depth", true}});
    CHECK(wait_for(seen, [&] { return seen.values["bad_messages"] == "1" && seen.health.find("no depth data") != std::string::npos; }));
  }
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK(seen.images.empty());
}

SRF_TEST(sensor_stream_node_says_when_the_app_is_not_listening) {
  FakeUsbmuxd usbmuxd(play("", ""), 3);  // 3 = connection refused
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  {
    iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}});
    CHECK(wait_for(seen, [&] { return seen.health.find("no app is listening on port 2345") != std::string::npos; }));
  }
  CHECK(usbmuxd.connect_request().find("<integer>7</integer>") != std::string::npos);
  CHECK(usbmuxd.connect_request().find("<integer>10505</integer>") != std::string::npos);  // port 2345 with its bytes swapped
}

SRF_TEST(sensor_stream_node_reports_no_fault_while_it_shuts_down) {
  for (int i = 0; i < 10; ++i) {  // the moment is short
    FakeUsbmuxd usbmuxd(play(frame(messages::imu()), kHeartbeat));
    srf_engine::Context context;
    Seen seen;
    const Watch watch(context, seen);
    {
      iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.0002}, {"data_timeout", 60.0}});
      CHECK(wait_for(seen, [&] { return seen.health == "ok"; }));
    }
    std::lock_guard<std::mutex> lock(seen.mutex);
    for (const auto& health : seen.healths) CHECK(health.find(iphone_srf::PhonePort::kEnded) == std::string::npos);
  }
}

SRF_TEST(sensor_stream_node_comes_back_after_an_unplug) {
  const std::string imu = frame(messages::imu());
  FakeUsbmuxd usbmuxd([&imu](const FakeUsbmuxd::Connection& connection, int number) {  // the first connection breaks after 0.2 s, the second one stays
    for (int i = 0; !connection.done() && (number > 0 || i < 40) && connection.send(imu); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  });
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}});
  CHECK(wait_for(seen, [&] { return seen.health == "ok" && seen.values["state"] == "streaming" && seen.values["reconnects"] == "0"; }));
  CHECK(wait_for(seen, [&] { return seen.health.find(" s ago, trying every second)") != std::string::npos && seen.values["state"] == "lost" && seen.values["waiting"] != "0.0"; }));
  CHECK(wait_for(seen, [&] { return seen.health == "ok (reconnected: 1)" && seen.values["state"] == "streaming"; }));
}

SRF_TEST(sensor_stream_node_says_to_tap_start_when_only_heartbeats_come_back) {  // seen on a real iPhone after a replug
  const std::string imu = frame(messages::imu());
  std::atomic<int> connections{0};
  std::atomic<bool> tapped{false};
  FakeUsbmuxd usbmuxd([&](const FakeUsbmuxd::Connection& connection, int number) {
    connections = number + 1;
    for (int i = 0; !connection.done() && (number > 0 || i < 40) && connection.send(number == 0 || tapped ? imu : kHeartbeat); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  iphone_srf::SensorStreamNode node(context, "sensor_stream", {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 0.5}});
  CHECK(wait_for(seen, [&] { return seen.health.find("tap Start Streaming in the app again") != std::string::npos && seen.values["state"] == "lost" && seen.values["connected"] == "true"; }));
  CHECK(wait_for(seen, [&] { return connections == 3; }));  // it tried one new connection by itself
  std::this_thread::sleep_for(std::chrono::milliseconds(6500));
  CHECK_EQ(3, connections.load());  // and only one: the user may be tapping
  tapped = true;
  CHECK(wait_for(seen, [&] { return seen.health == "ok (reconnected: 1)"; }));
}

SRF_TEST(sensor_stream_node_thins_out_the_cloud_and_drops_a_picture_it_cannot_shrink) {
  FakeUsbmuxd usbmuxd(play(kEverything, kEverything));
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  {
    iphone_srf::SensorStreamNode node(context, "sensor_stream",
                                      {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}, {"enable_color", true},
                                       {"enable_pointcloud", true}, {"pointcloud_decimation", std::int64_t{2}}, {"color_decimation", std::int64_t{2}}});
    CHECK(wait_for(seen, [&] { return seen.cloud && seen.values["bad_messages"] != "" && seen.values["bad_messages"] != "0"; }));
  }
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK(seen.images.empty());  // the test's picture is no real JPEG
  if (!seen.cloud) return;
  CHECK_EQ(1U, seen.cloud->width);  // of 2
  CHECK_EQ(seen.cloud->data.size(), static_cast<std::size_t>(seen.cloud->row_step));
  CHECK_EQ(seen.cloud->point_step, seen.cloud->row_step);
}

SRF_TEST(sensor_stream_node_skips_to_the_newest_when_it_is_later_than_max_delay) {
  std::atomic<int> connections{0};
  FakeUsbmuxd usbmuxd([&connections](const FakeUsbmuxd::Connection& connection, int number) {
    connections = number + 1;
    while (!connection.done() && connection.send(frame(messages::imu()))) std::this_thread::sleep_for(std::chrono::milliseconds(5));  // the same stamp: later and later
  });
  srf_engine::Context context;
  Seen seen;
  const Watch watch(context, seen);
  iphone_srf::SensorStreamNode node(context, "sensor_stream",
                                    {{"usbmuxd_socket", usbmuxd.path}, {"diagnostics_period", 0.05}, {"data_timeout", 60.0}, {"max_delay", 0.1}});
  const auto begin = std::chrono::steady_clock::now();
  CHECK(wait_for(seen, [&] { return connections >= 6 && seen.imu && seen.health.rfind("ok", 0) == 0; }));
  CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(4));  // without the second between tries after a fault
  std::lock_guard<std::mutex> lock(seen.mutex);
  CHECK_EQ(std::string("0"), seen.values["reconnects"]);  // nothing was lost
}
