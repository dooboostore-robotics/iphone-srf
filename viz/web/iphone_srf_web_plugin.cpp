#include "iphone_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>
#include <utility>

#include "srf_engine/net/net_protocol.hpp"

namespace iphone_srf::viz {

namespace {

std::string escape(const std::string& text) {
  std::string out;
  for (const unsigned char c : text) {
    char escaped[4];
    std::snprintf(escaped, sizeof(escaped), "%%%02X", c);
    out += std::isalnum(c) != 0 || c == '/' || c == '_' || c == '-' ? std::string(1, static_cast<char>(c)) : std::string(escaped);
  }
  return out;
}

std::string module_path(const Iphones& phones) {
  std::string query;
  if (phones.size() > 1 || !phones.front().prefix.empty())
    for (const auto& phone : phones) query += (query.empty() ? "?prefix=" : "&prefix=") + escape(phone.prefix);
  return "/iphone_srf.js" + query;
}

}  // namespace

IphoneWebPlugin::IphoneWebPlugin(Iphones phones) : VizWebPlugin({"iphone", "iPhone", module_path(checked(phones))}), phones_(std::move(phones)) {}

void IphoneWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(IPHONE_SRF_VIZ_WEB_WWW);
  host.add_lang(IPHONE_SRF_LANG);
  for (const auto& phone : phones_) {
    host.add_topic({phone.topic("imu/data"), srf_engine::net::Kind::Imu, srf_engine::QOS_SENSOR_DATA});  // the graphs
    host.add_topic({phone.topic("gps/fix"), srf_engine::net::Kind::NavSatFix, srf_engine::QOS_SENSOR_DATA});
  }
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, Iphones phones) {
  registry.add("iphone", [phones = checked(std::move(phones))] { return std::make_unique<IphoneWebPlugin>(phones); });
}

}  // namespace iphone_srf::viz
