#pragma once

#include "iphone_srf/phone_port.hpp"

namespace iphone_srf {

// A TCP port of this computer that an app on an iPhone connects to over Wi-Fi: the app is given this computer's address. One phone at a time.
// Any device on the same network can connect and what it sends is not encrypted: for a network you trust.
class WifiPort final : public PhonePort {
 public:
  explicit WifiPort(int port);  // 0 = any free one, see port()
  ~WifiPort() override;
  [[nodiscard]] int port() const { return bound_; }  // 0 until it listens

 private:
  [[nodiscard]] std::string connect_once() override;
  // A phone that is quiet stays: it connects before the user taps Start Streaming, and does not come back by itself. Quiet for 3 s, it gives way to one that comes anew
  [[nodiscard]] bool is_dead(int silent_reads) const override;

  const int port_;
  std::atomic<int> bound_{0};
  Socket server_;  // (the port's thread) stays open between connections, so that a phone that comes back is not refused
};

}  // namespace iphone_srf
