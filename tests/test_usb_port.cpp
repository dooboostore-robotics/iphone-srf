#include <chrono>
#include <string>
#include <thread>

#include "iphone_srf/clock_offset.hpp"
#include "iphone_srf/simulator/fake_usbmuxd.hpp"
#include "iphone_srf/usb_port.hpp"
#include "test_framework.hpp"

SRF_TEST(usb_port_stops_quickly_while_usbmuxd_hangs) {
  const std::string path = "/tmp/iphone_srf_test_" + std::to_string(::getpid()) + "_hang";
  ::unlink(path.c_str());
  const int server = iphone_srf::simulator::listen_at(path, 0);  // never accepts: the first port waits for an answer, the second one for its turn
  CHECK(server >= 0);
  iphone_srf::UsbPort first({path, 2345});
  iphone_srf::UsbPort second({path, 2345});
  first.start([] { return std::string(); });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  second.start([] { return std::string(); });
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const auto begin = std::chrono::steady_clock::now();
  first.stop();
  second.stop();
  CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(3));
  ::close(server);
  ::unlink(path.c_str());
}

SRF_TEST(clock_offset_follows_the_fastest_message) {
  iphone_srf::ClockOffset clock;
  CHECK_NEAR(1000.020, clock.to_local(5.00, 1000.020, true), 1e-9);  // 20 ms on the way
  CHECK_NEAR(1000.105, clock.to_local(5.10, 1000.105, true), 1e-9);  // 5 ms: a better look at the offset
  CHECK_NEAR(1000.205, clock.to_local(5.20, 1000.290, true), 1e-4);  // 90 ms late: the stamp does not move with it
  CHECK_NEAR(1000.305, clock.to_local(5.30, 1002.700, true), 1e-3);  // the Wi-Fi stood still for 2.4 s: all that waited comes at once, with its own time
  CHECK_NEAR(1002.605, clock.to_local(7.60, 1002.701, true), 1e-3);
  CHECK_NEAR(1002.805, clock.to_local(7.80, 1002.805, true), 1e-3);
  CHECK_NEAR(2000.0, clock.to_local(1.0, 2000.0, true), 1e-9);       // the phone was started again
}

SRF_TEST(clock_offset_is_set_by_small_messages) {
  iphone_srf::ClockOffset clock;
  CHECK_NEAR(1000.050, clock.to_local(5.00, 1000.050, false), 1e-9);  // an image, and nothing small yet
  CHECK_NEAR(1000.110, clock.to_local(5.10, 1000.110, true), 1e-9);   // the IMU came faster
  CHECK_NEAR(1000.210, clock.to_local(5.20, 1000.201, false), 1e-9);  // an image only uses the offset, even when it looks faster
  CHECK_NEAR(1000.310, clock.to_local(5.30, 1000.310, true), 1e-4);
  CHECK_NEAR(1000.400, clock.to_local(99.0, 1000.400, false), 1e-9);  // an image with another clock gets its arrival time...
  CHECK_NEAR(1000.510, clock.to_local(5.50, 1000.510, true), 1e-4);   // ...and does not disturb the IMU
  CHECK_NEAR(1002.505, clock.to_local(7.50, 1002.505, false), 1e-9);  // the IMU is off: images set the offset
}
