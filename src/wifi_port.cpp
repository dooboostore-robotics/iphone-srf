#include "iphone_srf/wifi_port.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <string>

namespace iphone_srf {

namespace {

// The IPv4 addresses of this computer that a phone may reach: "192.168.0.7", or several with " or " between them
std::string addresses() {
  ifaddrs* list = nullptr;
  if (::getifaddrs(&list) != 0) return "this computer's address";
  std::string all;
  for (const ifaddrs* it = list; it != nullptr; it = it->ifa_next) {
    if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET || (it->ifa_flags & IFF_LOOPBACK) != 0 || (it->ifa_flags & IFF_RUNNING) == 0) continue;
    sockaddr_in address{};
    std::memcpy(&address, it->ifa_addr, sizeof(address));
    std::array<char, INET_ADDRSTRLEN> text{};
    if (::inet_ntop(AF_INET, &address.sin_addr, text.data(), text.size()) == nullptr) continue;
    if (std::strncmp(text.data(), "169.254.", 8) == 0) continue;  // link-local: no router leads there
    all += (all.empty() ? "" : " or ") + std::string(text.data());
  }
  ::freeifaddrs(list);
  return all.empty() ? "this computer's address (it is on no network now)" : all;
}

}  // namespace

WifiPort::WifiPort(int port) : port_(port) {}

WifiPort::~WifiPort() { stop(); }

std::string WifiPort::connect_once() {
  if (server_.fd < 0) {
    Socket server;
    server.fd = ::socket(AF_INET, SOCK_STREAM, 0);
    const int on = 1;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(static_cast<std::uint16_t>(port_));
    socklen_t size = sizeof(address);
    if (server.fd < 0 || ::setsockopt(server.fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)) != 0 ||
        ::bind(server.fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0 || ::listen(server.fd, 1) != 0 ||
        ::getsockname(server.fd, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
      return "cannot listen on port " + std::to_string(port_) + " of this computer: " + std::strerror(errno);
    }
    server_.fd = server.fd, server.fd = -1;
    bound_ = ntohs(address.sin_port);
  }
  set_trouble("waiting for the iPhone - in the app choose Wi-Fi, enter " + addresses() + " port " + std::to_string(bound_) + " and start streaming");
  Socket phone;
  while (phone.fd < 0) {
    if (stopping()) return "stopped";
    pollfd wait{server_.fd, POLLIN, 0};
    if (::poll(&wait, 1, 200) > 0) phone.fd = ::accept(server_.fd, nullptr, nullptr);
  }
  const timeval timeout{0, 200'000};  // so that stop() is heard
  const int on = 1, idle = 5, interval = 2, tries = 3;  // a phone that left the network answers no probe: the read fails after 11 s
#ifdef TCP_KEEPIDLE
  constexpr int kIdle = TCP_KEEPIDLE;
#else
  constexpr int kIdle = TCP_KEEPALIVE;  // macOS
#endif
  if (::setsockopt(phone.fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 || ::setsockopt(phone.fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on)) != 0 ||
      ::setsockopt(phone.fd, IPPROTO_TCP, kIdle, &idle, sizeof(idle)) != 0 || ::setsockopt(phone.fd, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval)) != 0 ||
      ::setsockopt(phone.fd, IPPROTO_TCP, TCP_KEEPCNT, &tries, sizeof(tries)) != 0) {
    return "the connection of the iPhone cannot be used";
  }
  return run(phone.fd);
}

bool WifiPort::is_dead(int silent_reads) const {
  pollfd next{server_.fd, POLLIN, 0};
  return PhonePort::is_dead(silent_reads) && ::poll(&next, 1, 0) > 0;
}

}  // namespace iphone_srf
