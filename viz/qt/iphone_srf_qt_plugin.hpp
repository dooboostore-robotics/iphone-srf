#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;

namespace iphone_srf::viz {

// iPhone dock for the Qt viewer: the phone's diagnostics status (SensorStreamNode) — level, message, rate of each kind of
// data, turning speed, acceleration, bad messages, sample age.
// One on/off button per kind of data sets the node's enable_* parameter. Works from a remote viewer. status_name is the
// node's diagnostics_name ("iPhone"), node its name.
class IphoneQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit IphoneQtPlugin(std::string status_name = "iPhone", std::string node = "sensor_stream");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void refresh();
  void toggle(std::size_t stream);

  std::string status_name_;
  std::string node_;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  std::array<QLabel*, 4> rates_{};  // imu, color, depth, point cloud
  std::array<QPushButton*, 4> buttons_{};  // the same
  QLabel* turning_ = nullptr;
  QLabel* acceleration_ = nullptr;
  QLabel* bad_ = nullptr;
  QLabel* age_ = nullptr;
};

// Adds the plugin as "iphone" (select it with --plugins …,iphone).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "iPhone", std::string node = "sensor_stream");

}  // namespace iphone_srf::viz
