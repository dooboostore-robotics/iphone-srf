#pragma once
// Which phones a viewer shows: the app gives one per phone when it registers the plugin (web, Qt and terminal alike).
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace iphone_srf::viz {

struct IphoneOptions {
  std::string prefix;  // SensorStreamNode's parameter of the same name. "" = the only phone, with the plain names

  [[nodiscard]] std::string topic(const std::string& name) const { return prefix.empty() ? name : prefix + "/" + name; }
  [[nodiscard]] std::string node() const { return topic("sensor_stream"); }
  [[nodiscard]] std::string status_name() const { return prefix.empty() ? "iPhone" : prefix; }  // on `diagnostics`
};
using Iphones = std::vector<IphoneOptions>;

// The same list, or std::invalid_argument: two phones under one prefix would be drawn into each other
[[nodiscard]] inline Iphones checked(Iphones phones) {
  if (phones.empty()) throw std::invalid_argument("iPhone plugin: no phone given");
  std::set<std::string> seen;
  for (const auto& phone : phones) {
    if (!seen.insert(phone.prefix).second) throw std::invalid_argument("iPhone plugin: the prefix \"" + phone.prefix + "\" is given twice");
  }
  return phones;
}

}  // namespace iphone_srf::viz
