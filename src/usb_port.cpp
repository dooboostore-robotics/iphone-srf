#include "iphone_srf/usb_port.hpp"

#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <utility>

namespace iphone_srf {

namespace {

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

std::string UsbPort::connect_once() {
  std::string reply;
  std::optional<long> device;
  {
    Socket list;
    if (!open(list.fd) || !ask(list.fd, "<key>MessageType</key><string>ListDevices</string>", reply)) {
      return "usbmuxd is not running - it starts when an iPhone is plugged in";
    }
    // macOS also lists phones it only knows over Wi-Fi, and another phone may come first: take the first one on the cable
    constexpr const char* kType = "<key>ConnectionType</key>";
    if (reply.find(kType) == std::string::npos) device = integer_after(reply, "DeviceID");
    for (std::size_t at = reply.find(kType); !device && at != std::string::npos; at = reply.find(kType, at + 1)) {
      const std::size_t value = reply.find("<string>", at);
      if (value != std::string::npos && reply.compare(value, 20, "<string>USB</string>") == 0) device = integer_after(reply.substr(value), "DeviceID");
    }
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
  return run(phone.fd);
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

}  // namespace iphone_srf
