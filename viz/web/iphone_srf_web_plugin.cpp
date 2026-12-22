#include "iphone_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>
#include <utility>

#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/topic.hpp"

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

std::string module_path(const std::string& status_name, const std::string& node, const std::string& imu_topic, const std::string& gps_topic, const std::string& color_topic) {
  std::string query;
  const auto add = [&query](const char* key, const std::string& value, const char* usual) {
    if (value != usual) query += (query.empty() ? "?" : "&") + (key + ("=" + escape(value)));
  };
  add("status", status_name, "iPhone");
  add("node", node, "sensor_stream");
  add("imu", imu_topic, "imu/data");
  add("gps", gps_topic, "gps/fix");
  add("color", color_topic, "color_image/compressed");
  return "/plugins/iphone.js" + query;
}

}  // namespace

IphoneWebPlugin::IphoneWebPlugin(const std::string& status_name, const std::string& node, std::string imu_topic, std::string gps_topic, const std::string& color_topic)
    : VizWebPlugin({"iphone", "iPhone", module_path(status_name, node, imu_topic, gps_topic, color_topic)}), imu_topic_(std::move(imu_topic)), gps_topic_(std::move(gps_topic)) {}

void IphoneWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(IPHONE_SRF_VIZ_WEB_WWW);
  host.add_topic({imu_topic_, srf_engine::net::Kind::Imu, srf_engine::QOS_SENSOR_DATA});  // the graphs
  host.add_topic({gps_topic_, srf_engine::net::Kind::NavSatFix, srf_engine::QOS_SENSOR_DATA});
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name, std::string node, std::string imu_topic, std::string gps_topic, std::string color_topic) {
  registry.add("iphone", [status_name, node, imu_topic, gps_topic, color_topic] { return std::make_unique<IphoneWebPlugin>(status_name, node, imu_topic, gps_topic, color_topic); });
}

}  // namespace iphone_srf::viz
