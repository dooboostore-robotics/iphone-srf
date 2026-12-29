#pragma once

#include "core/iphone_options.hpp"
#include "srf_viz/web/viz_web_plugins.hpp"

namespace iphone_srf::viz {

// iPhones for the web viewer: the browser module /iphone_srf.js (made from viz/web/front/index.ts; this repo's artifacts/viz/web, which
// configure() adds to the gateway's static folders). Main tab "iPhone": for each phone its color and depth picture, its attitude and live graphs, side by side.
// Right panel "iPhone": for each phone the diagnostics status, then the settings (params/set). See README "Viewer plugins".
// The prefixes reach the module as ?prefix=…&prefix=…
class IphoneWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  explicit IphoneWebPlugin(Iphones phones = {{}});
  void configure(srf_viz::web::VizWebHost& host) override;

 private:
  Iphones phones_;
};

// Adds the plugin as "iphone":  register_web_plugin(registry, {{.prefix = "iphone_left"}, {.prefix = "iphone_right"}});
void register_web_plugin(srf_viz::web::VizWebPluginRegistry& registry, Iphones phones = {{}});

}  // namespace iphone_srf::viz
