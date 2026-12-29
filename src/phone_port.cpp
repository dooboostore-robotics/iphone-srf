#include "iphone_srf/phone_port.hpp"

#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <utility>

namespace iphone_srf {

namespace {
constexpr int kSilentReads = 15;  // × 200 ms (the receive timeout of the sockets) = 3 s without a byte: the app sends heartbeats over the cable, so the connection is dead
}  // namespace

Socket::~Socket() {
  if (fd >= 0) ::close(fd);
}

void PhonePort::start(Session session) {
  if (worker_.joinable()) return;
  session_ = std::move(session);
  stop_ = false;
  worker_ = std::thread([this] { work(); });
}

void PhonePort::stop() {
  stop_ = true;
  if (worker_.joinable()) worker_.join();
}

std::string PhonePort::trouble() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return trouble_;
}

void PhonePort::set_trouble(std::string why) {
  std::lock_guard<std::mutex> lock(mutex_);
  trouble_ = std::move(why);
}

void PhonePort::work() {
  while (!stop_) {
    std::string why = connect_once();
    if (why.empty()) continue;  // the session asked for a new connection: right away, and no trouble to tell
    connected_ = false;
    set_trouble(std::move(why));
    for (int i = 0; i < 10 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
}

std::string PhonePort::run(int fd) {
  set_trouble("");
  connected_ = true;
  fd_ = fd;
  return session_();
}

bool PhonePort::is_dead(int silent_reads) const { return silent_reads >= kSilentReads; }

bool PhonePort::read_exactly(int fd, void* to, std::size_t size) const {
  auto* at = static_cast<char*>(to);
  int silent = 0;
  while (size > 0) {
    if (stop_) return false;
    const ssize_t got = ::recv(fd, at, size, 0);
    if (got > 0) {
      at += got;
      size -= static_cast<std::size_t>(got);
      silent = 0;
    } else if (got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) || is_dead(++silent)) {
      return false;
    }
  }
  return true;
}

}  // namespace iphone_srf
