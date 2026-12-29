#pragma once
// Stands in for usbmuxd with one phone (device 7) whose app listens on every port. Used by the tests and by the simulated
// phone; needs no simulator. Point the node's usbmuxd_socket parameter at `path`.
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace iphone_srf::simulator {

// A Unix socket that listens at the path, -1 = it could not
inline int listen_at(const std::string& path, int backlog) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (path.size() >= sizeof(address.sun_path)) return -1;
  std::copy(path.begin(), path.end(), address.sun_path);
  const int server = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (server < 0) return -1;
  if (::bind(server, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 && ::listen(server, backlog) == 0) return server;
  ::close(server);
  return -1;
}

class FakeUsbmuxd {
 public:
  // One connection to the app on the phone
  class Connection {
   public:
    Connection(int fd, const std::atomic<bool>& done) : fd_(fd), done_(done) {}
    // false = the other side is gone
    [[nodiscard]] bool send(const std::string& bytes) const {
#ifdef MSG_NOSIGNAL
      constexpr int kFlags = MSG_NOSIGNAL;
#else
      constexpr int kFlags = 0;
#endif
      return ::send(fd_, bytes.data(), bytes.size(), kFlags) == static_cast<ssize_t>(bytes.size());
    }
    [[nodiscard]] bool done() const { return done_; }  // the phone is being unplugged: return
    void hold() const {
      while (!done_) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

   private:
    int fd_;
    const std::atomic<bool>& done_;
  };
  using App = std::function<void(const Connection&, int)>;  // connection, its number from 0; it is closed when this returns

  // connect_result: 0 = the app listens, 3 = connection refused
  explicit FakeUsbmuxd(App app, int connect_result = 0) : app_(std::move(app)), connect_result_(connect_result) {
    std::string folder = "/tmp/iphone_srf_XXXXXX";
    if (::mkdtemp(folder.data()) == nullptr) throw std::runtime_error("no folder for the fake usbmuxd in /tmp");
    path = folder + "/usbmuxd";
    server_ = listen_at(path, 4);
    if (server_ < 0) throw std::runtime_error("the fake usbmuxd cannot listen at " + path);
    thread_ = std::thread([this] { serve(); });
  }
  ~FakeUsbmuxd() {
    done_ = true;
    thread_.join();
    ::close(server_);
    ::unlink(path.c_str());
    ::rmdir(path.substr(0, path.rfind('/')).c_str());
  }
  FakeUsbmuxd(const FakeUsbmuxd&) = delete;
  FakeUsbmuxd& operator=(const FakeUsbmuxd&) = delete;

  std::string path;
  // The last request to connect to the app
  [[nodiscard]] std::string connect_request() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connect_request_;
  }

 private:
  static bool readable(int fd) {
    pollfd waiting{fd, POLLIN, 0};
    return ::poll(&waiting, 1, 20) > 0;
  }
  [[nodiscard]] std::string request(int fd) const {
    while (!done_ && !readable(fd)) {
    }
    std::string in(4096, '\0');
    const ssize_t got = done_ ? 0 : ::read(fd, in.data(), in.size());
    return in.substr(0, static_cast<std::size_t>(std::max<ssize_t>(0, got)));
  }
  static std::string answer(const std::string& plist) {
    std::string out(16, '\0');
    const auto size = static_cast<std::uint32_t>(16 + plist.size());
    for (int byte = 0; byte < 4; ++byte) out[static_cast<std::size_t>(byte)] = static_cast<char>((size >> (8 * byte)) & 0xFF);
    return out + plist;
  }
  void serve() {
    for (int number = 0; !done_;) {
      if (!readable(server_)) continue;
      const int fd = ::accept(server_, nullptr, nullptr);
#ifdef SO_NOSIGPIPE  // macOS
      const int on = 1;
      (void)::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
      const Connection connection(fd, done_);
      const std::string asked = request(fd);
      if (asked.find("<string>Connect</string>") == std::string::npos) {
        (void)connection.send(answer("<dict><key>DeviceList</key><array><dict><key>DeviceID</key><integer>7</integer></dict></array></dict>"));
      } else {
        {
          std::lock_guard<std::mutex> lock(mutex_);
          connect_request_ = asked;
        }
        const bool sent = connection.send(answer("<dict><key>MessageType</key><string>Result</string><key>Number</key><integer>" + std::to_string(connect_result_) + "</integer></dict>"));
        if (sent && connect_result_ == 0) app_(connection, number++);
      }
      ::close(fd);
    }
  }

  const App app_;
  const int connect_result_;
  int server_ = -1;
  mutable std::mutex mutex_;
  std::string connect_request_;  // (mutex_)
  std::atomic<bool> done_{false};
  std::thread thread_;
};

}  // namespace iphone_srf::simulator
