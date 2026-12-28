#pragma once

#include <string>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace iphone_srf::viz {

// iPhone for the web viewer: the browser module /iphone_srf.js (made from viz/web/front/index.ts; this repo's artifacts/viz/web, which
// configure() adds to the gateway's static folders). Main tab "iPhone": live graphs, attitude and picture. Right panel "iPhone": the diagnostics status, then the settings
// (params/set). See README "Viewer plugins". The topics are forwarded to the browser. Names other than the defaults reach the module as
// ?status= · ?node= · ?imu= · ?gps= · ?color=.
class IphoneWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit IphoneWebPlugin(const std::string& status_name = "iPhone", const std::string& node = "sensor_stream",
                           std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix", const std::string& color_topic = "color_image/compressed");
  void configure(srf_viz::web::VizWebHost& host) override;

 private:
  std::string imu_topic_;
  std::string gps_topic_;
};

// Adds the plugin as "iphone".
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, std::string status_name = "iPhone", std::string node = "sensor_stream",
                         std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix", std::string color_topic = "color_image/compressed");

}  // namespace iphone_srf::viz
