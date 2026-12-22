#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace iphone_srf::viz {

// iPhone panel for the web viewer: the browser module /plugins/iphone.js (this repo's viz/web/www, which
// configure() adds to the gateway's static folders) shows the phone's diagnostics status — level, message,
// rate of each kind of data, turning speed, acceleration, bad messages, sample age (diagnostics is forwarded by the gateway
// by default) — and one on/off button per kind of data, which sets the node's enable_* parameter (params/set).
// Names other than the defaults reach the module as ?status= · ?node=.
class IphoneWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit IphoneWebPlugin(const std::string& status_name = "iPhone", const std::string& node = "sensor_stream");
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugin as "iphone".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "iPhone", std::string node = "sensor_stream");

}  // namespace iphone_srf::viz
