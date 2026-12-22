#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace iphone_srf {

// A TCP port of an app on an iPhone that hangs on a USB cable, reached through usbmuxd (the system's iPhone USB service).
// Knows nothing about the app: a thread connects, calls the session, which read()s until it gives up, and connects again.
class UsbPort {
 public:
  struct Options {
    std::string usbmuxd_socket = "/var/run/usbmuxd";  // Linux and macOS
    int port = 0;                                     // the app's port on the phone
  };
  using Session = std::function<std::string()>;  // called on the port's thread for each connection; returns why it ended
  static constexpr const char* kEnded = "the app closed the connection or sent nothing for 3 s";  // what to return after a failed read()

  explicit UsbPort(Options options);
  ~UsbPort();
  UsbPort(const UsbPort&) = delete;
  UsbPort& operator=(const UsbPort&) = delete;

  void start(Session session);
  void stop();
  // For the session only: waits for exactly size bytes. false = closed, silent for 3 s, or stop()
  [[nodiscard]] bool read(void* to, std::size_t size) const { return read_exactly(fd_, to, size); }
  [[nodiscard]] bool is_connected() const { return connected_; }
  // Why there is no connection, in words that say what to do ("" while connected)
  [[nodiscard]] std::string trouble() const;

 private:
  void work();
  [[nodiscard]] std::string connect_once();  // connects and runs the session; returns why it is over
  [[nodiscard]] bool open(int& fd) const;
  [[nodiscard]] bool ask(int fd, const std::string& keys, std::string& reply) const;
  [[nodiscard]] bool read_exactly(int fd, void* to, std::size_t size) const;

  const Options options_;
  Session session_;
  int fd_ = -1;  // (the port's thread)
  std::atomic<bool> stop_{false};
  std::atomic<bool> connected_{false};
  mutable std::mutex mutex_;
  std::string trouble_;  // (mutex_)
  std::thread worker_;
};

}  // namespace iphone_srf
