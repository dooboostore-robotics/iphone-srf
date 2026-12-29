#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace iphone_srf {

// The byte stream of an app on an iPhone. Knows nothing about the app: a thread connects, calls the session, which read()s until it gives up,
// and connects again. UsbPort goes to the phone over the cable, WifiPort waits for the phone to come.
class PhonePort {
 public:
  using Session = std::function<std::string()>;  // called on the port's thread for each connection; returns why it ended ("" = connect again at once)
  static constexpr const char* kEnded = "the app closed the connection or does not answer any more";  // what to return after a failed read()

  virtual ~PhonePort() = default;  // the derived class calls stop() in its own destructor: the thread uses it
  PhonePort(const PhonePort&) = delete;
  PhonePort& operator=(const PhonePort&) = delete;

  void start(Session session);
  void stop();
  // For the session only: waits for exactly size bytes. false = closed, dead, or stop()
  [[nodiscard]] bool read(void* to, std::size_t size) const { return read_exactly(fd_, to, size); }
  [[nodiscard]] bool is_connected() const { return connected_; }
  // Why there is no connection, in words that say what to do ("" while connected)
  [[nodiscard]] std::string trouble() const;

 protected:
  PhonePort() = default;
  [[nodiscard]] virtual std::string connect_once() = 0;  // connects and returns run(fd), or why it could not
  [[nodiscard]] std::string run(int fd);                 // the session on this connection; the caller closes fd
  [[nodiscard]] bool read_exactly(int fd, void* to, std::size_t size) const;
  [[nodiscard]] bool stopping() const { return stop_; }
  void set_trouble(std::string why);
  // Asked after every 200 ms without a byte (silent_reads in a row): is the connection given up? Here: after 3 s
  [[nodiscard]] virtual bool is_dead(int silent_reads) const;

 private:
  void work();

  Session session_;
  int fd_ = -1;  // (the port's thread)
  std::atomic<bool> stop_{false};
  std::atomic<bool> connected_{false};
  mutable std::mutex mutex_;
  std::string trouble_;  // (mutex_)
  std::thread worker_;
};

// Closes its file descriptor
struct Socket {
  int fd = -1;
  Socket() = default;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  ~Socket();
};

}  // namespace iphone_srf
