#include "iphone_srf_web_plugin.hpp"

#include <cctype>
#include <cstdio>
#include <memory>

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

std::string module_path(const std::string& status_name, const std::string& node) {
  std::string query;
  if (status_name != "iPhone") query = "?status=" + escape(status_name);
  if (node != "sensor_stream") query += (query.empty() ? "?" : "&") + ("node=" + escape(node));
  return "/plugins/iphone.js" + query;
}

}  // namespace

IphoneWebPlugin::IphoneWebPlugin(const std::string& status_name, const std::string& node)
    : VizWebPlugin({"iphone", "iPhone", module_path(status_name, node)}) {}

void IphoneWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(IPHONE_SRF_VIZ_WEB_WWW);
}

void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name, std::string node) {
  registry.add("iphone", [status_name, node] { return std::make_unique<IphoneWebPlugin>(status_name, node); });
}

}  // namespace iphone_srf::viz
