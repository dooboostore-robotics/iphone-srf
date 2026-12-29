#pragma once

#include <memory>
#include <vector>

#include "core/iphone_options.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QTimer;

namespace iphone_srf::viz {

class IphoneView;

// iPhones for the Qt viewer: for each phone one IphoneView (iphone_view.hpp).
//   Main tab "iPhone": the phones side by side. Right dock "iPhone": below each other.
// Works from a remote viewer.
class IphoneQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit IphoneQtPlugin(Iphones phones = {{}});
  ~IphoneQtPlugin() override;
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  Iphones options_;
  std::vector<std::unique_ptr<IphoneView>> phones_;
  QTimer* timer_ = nullptr;
  QTimer* tab_timer_ = nullptr;
};

// Adds the plugin as "iphone" (select it with --plugins …,iphone):  register_qt_plugin(registry, {{.prefix = "iphone_left"}, {.prefix = "iphone_right"}});
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, Iphones phones = {{}});

}  // namespace iphone_srf::viz
