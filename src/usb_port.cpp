#include "iphone_srf/usb_port.hpp"

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <utility>

namespace iphone_srf {

namespace {

constexpr int kSilentReads = 15;  // × 200 ms = 3 s without a byte: the connection is dead

struct Socket {
  int fd = -1;
  Socket() = default;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  ~Socket() {
    if (fd >= 0) ::close(fd);
  }
};

std::uint32_t little_endian(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[3]) << 24 | static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[1]) << 8 | p[0];
}

// The integer that follows a key in a property list
std::optional<long> integer_after(const std::string& plist, const std::string& key) {
  const auto at = plist.find("<key>" + key + "</key>");
  const auto number = at == std::string::npos ? at : plist.find("<integer>", at);
  if (number == std::string::npos) return std::nullopt;
  return std::strtol(plist.c_str() + number + 9, nullptr, 10);
}

}  // namespace

UsbPort::UsbPort(Options options) : options_(std::move(options)) {}

UsbPort::~UsbPort() { stop(); }

void UsbPort::start(Session session) {
  if (worker_.joinable()) return;
  session_ = std::move(session);
  stop_ = false;
  worker_ = std::thread([this] { work(); });
}

void UsbPort::stop() {
  stop_ = true;
  if (worker_.joinable()) worker_.join();
}

std::string UsbPort::trouble() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return trouble_;
}

void UsbPort::work() {
  while (!stop_) {
    std::string why = connect_once();
    connected_ = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      trouble_ = std::move(why);
    }
    for (int i = 0; i < 10 && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
}

std::string UsbPort::connect_once() {
  std::string reply;
  std::optional<long> device;
  {
    Socket list;
    if (!open(list.fd) || !ask(list.fd, "<key>MessageType</key><string>ListDevices</string>", reply)) {
      return "usbmuxd is not running - it starts when an iPhone is plugged in";
    }
    device = integer_after(reply, "DeviceID");
  }
  if (!device) return "no iPhone on USB - plug it in, unlock it and tap Trust";
  Socket phone;
  const int swapped = ((options_.port & 0xFF) << 8) | (options_.port >> 8);  // usbmuxd wants the port in network byte order
  if (!open(phone.fd) || !ask(phone.fd,
                              "<key>MessageType</key><string>Connect</string><key>DeviceID</key><integer>" + std::to_string(*device) +
                                  "</integer><key>PortNumber</key><integer>" + std::to_string(swapped) + "</integer>",
                              reply)) {
    return "usbmuxd closed the connection";
  }
  if (integer_after(reply, "Number") != 0) return "no app is listening on port " + std::to_string(options_.port) + " of the iPhone - open the app and start streaming over USB";
  {
    std::lock_guard<std::mutex> lock(mutex_);
    trouble_.clear();
  }
  connected_ = true;
  fd_ = phone.fd;
  return session_();
}

bool UsbPort::open(int& fd) const {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (options_.usbmuxd_socket.size() >= sizeof(address.sun_path)) return false;
  std::memcpy(address.sun_path, options_.usbmuxd_socket.c_str(), options_.usbmuxd_socket.size() + 1);
  fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return false;
#ifdef SO_NOSIGPIPE  // macOS
  const int on = 1;
  (void)::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
  const timeval wait{0, 200'000};  // so that stop() is heard
  return ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait)) == 0 &&
         ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait)) == 0 &&  // connect() waits on this one
         ::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
}

// One usbmuxd request: a 16-byte header (size, 1 = property list, 8 = request, tag; little endian) and a property list
bool UsbPort::ask(int fd, const std::string& keys, std::string& reply) const {
  const std::string plist =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?><plist version=\"1.0\"><dict>" + keys +
      "<key>ProgName</key><string>iphone_srf</string><key>ClientVersionString</key><string>iphone_srf</string>"
      "<key>kLibUSBMuxVersion</key><integer>3</integer></dict></plist>";
  std::string out;
  for (const std::uint32_t word : {static_cast<std::uint32_t>(16 + plist.size()), 1U, 8U, 1U}) {
    for (int byte = 0; byte < 4; ++byte) out += static_cast<char>((word >> (8 * byte)) & 0xFF);
  }
  out += plist;
#ifdef MSG_NOSIGNAL
  constexpr int kFlags = MSG_NOSIGNAL;
#else
  constexpr int kFlags = 0;
#endif
  if (::send(fd, out.data(), out.size(), kFlags) != static_cast<ssize_t>(out.size())) return false;
  std::array<std::uint8_t, 16> header{};
  if (!read_exactly(fd, header.data(), header.size())) return false;
  const std::uint32_t size = little_endian(header.data());
  if (size < 16 || size > (1U << 20)) return false;
  reply.resize(size - 16);
  return read_exactly(fd, reply.data(), reply.size());
}

bool UsbPort::read_exactly(int fd, void* to, std::size_t size) const {
  auto* at = static_cast<char*>(to);
  int silent = 0;
  while (size > 0) {
    if (stop_) return false;
    const ssize_t got = ::recv(fd, at, size, 0);
    if (got > 0) {
      at += got;
      size -= static_cast<std::size_t>(got);
      silent = 0;
    } else if (got == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) || ++silent >= kSilentReads) {
      return false;
    }
  }
  return true;
}

}  // namespace iphone_srf
