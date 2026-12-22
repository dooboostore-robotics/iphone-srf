#pragma once
// Stands in for usbmuxd with one phone (device 7)
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

#include "test_framework.hpp"

// A Unix socket that listens at the path
inline int listen_at(const std::string& path, int backlog) {
  ::unlink(path.c_str());
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::copy(path.begin(), path.end(), address.sun_path);
  const int server = ::socket(AF_UNIX, SOCK_STREAM, 0);
  CHECK(::bind(server, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0 && ::listen(server, backlog) == 0);
  return server;
}

class FakeUsbmuxd {
 public:
  // connect_result: 0 = the app listens and sends these bytes, 3 = connection refused
  // repeat: sent again and again after that, so that the port does not take the silence for a dead connection
  explicit FakeUsbmuxd(int connect_result, std::string stream = {}, std::string repeat = {})
      : connect_result_(connect_result), stream_(std::move(stream)), repeat_(std::move(repeat)) {
    std::signal(SIGPIPE, SIG_IGN);  // the port may close first
    path = "/tmp/iphone_srf_test_" + std::to_string(::getpid()) + "_" + std::to_string(connect_result);
    server_ = listen_at(path, 4);
    thread_ = std::thread([this] { serve(); });
  }
  ~FakeUsbmuxd() {
    done_ = true;
    thread_.join();
    ::close(server_);
    ::unlink(path.c_str());
  }
  std::string path;
  std::string connect_request;  // read after the port is gone

 private:
  static std::string request(int fd) {
    std::string in(4096, '\0');
    const ssize_t got = ::read(fd, in.data(), in.size());
    return in.substr(0, static_cast<std::size_t>(std::max<ssize_t>(0, got)));
  }
  static void answer(int fd, const std::string& plist) {
    std::string out(16, '\0');
    const auto size = static_cast<std::uint32_t>(16 + plist.size());
    for (int byte = 0; byte < 4; ++byte) out[static_cast<std::size_t>(byte)] = static_cast<char>((size >> (8 * byte)) & 0xFF);
    out += plist;
    (void)!::write(fd, out.data(), out.size());
  }
  int next_connection() {  // -1 = nobody came before the end
    while (!done_) {
      pollfd waiting{server_, POLLIN, 0};
      if (::poll(&waiting, 1, 20) > 0) return ::accept(server_, nullptr, nullptr);
    }
    return -1;
  }
  void serve() {
    const int list = next_connection();
    (void)request(list);
    answer(list, "<dict><key>DeviceList</key><array><dict><key>DeviceID</key><integer>7</integer></dict></array></dict>");
    const int stream = next_connection();
    connect_request = request(stream);
    answer(stream, "<dict><key>MessageType</key><string>Result</string><key>Number</key><integer>" + std::to_string(connect_result_) + "</integer></dict>");
    for (const char byte : stream_) (void)!::write(stream, &byte, 1);  // may arrive in pieces
    while (!done_ && connect_result_ == 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      (void)!::write(stream, repeat_.data(), repeat_.size());
    }
    ::close(stream);
    ::close(list);
  }

  const int connect_result_;
  const std::string stream_;
  const std::string repeat_;
  int server_ = -1;
  std::atomic<bool> done_{false};
  std::thread thread_;
};
