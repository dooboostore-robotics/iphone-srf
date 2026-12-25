#pragma once

#include <string>

#include "iphone_srf/phone_port.hpp"

namespace iphone_srf {

// A TCP port of an app on an iPhone that hangs on a USB cable, reached through usbmuxd (the system's iPhone USB service)
class UsbPort final : public PhonePort {
 public:
  struct Options {
    std::string usbmuxd_socket = "/var/run/usbmuxd";  // Linux and macOS
    int port = 0;                                     // the app's port on the phone
  };

  explicit UsbPort(Options options);
  ~UsbPort() override;

 private:
  [[nodiscard]] std::string connect_once() override;
  [[nodiscard]] bool open(int& fd) const;
  [[nodiscard]] bool ask(int fd, const std::string& keys, std::string& reply) const;

  const Options options_;
};

}  // namespace iphone_srf
