#pragma once

#include <QString>

#include <array>
#include <cstddef>
#include <memory>
#include <string>

#include "srf_engine/msgs.hpp"
#include "srf_engine/topic.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QPushButton;
class QTimer;
class QWidget;

namespace srf_viz::qt {
class AttitudeView;
class TimeChartView;
class TopicPicker;
}  // namespace srf_viz::qt

namespace iphone_srf::viz {

// iPhone for the Qt viewer (SensorStreamNode).
//   Main tab "iPhone": graphs of the IMU (imu_topic: acceleration, turning speed, orientation), of the GPS error (gps_topic, once there is a
//     fix) and of how often each kind of data arrives,
//     the phone's attitude, and its picture (color_topic, jpeg; received only while the tab is to be seen and the color switch is on).
//   Right dock "iPhone": the diagnostics status — level, message, rates, turning speed, acceleration, bad messages, sample
//     age, clock offset, position — then the topics to
//     read and one on/off button per kind of data (the node's enable_* parameters).
// Works from a remote viewer. status_name is the node's diagnostics_name ("iPhone"), node its name.
class IphoneQtPlugin final : public srf_viz::qt::VizPlugin {
 public:
  explicit IphoneQtPlugin(std::string status_name = "iPhone", std::string node = "sensor_stream", std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix",
                          std::string color_topic = "color_image/compressed");
  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  struct State;
  void add_dock();
  void add_tab();
  void listen_imu(const std::string& topic);
  void listen_gps(const std::string& topic);
  void refresh();      // the dock
  void refresh_tab();  // the tab, more often
  void toggle(std::size_t stream);

  std::string status_name_;
  std::string node_;
  std::string imu_topic_;  // what the app gave; the dock's pickers may choose others
  std::string gps_topic_;
  std::string color_topic_;
  srf_viz::qt::VizHost* host_ = nullptr;
  std::shared_ptr<State> state_;
  srf_engine::Subscription<srf_engine::msgs::Imu> imu_;
  srf_engine::Subscription<srf_engine::msgs::NavSatFix> gps_;
  srf_viz::qt::TopicPicker* imu_picker_ = nullptr;
  srf_viz::qt::TopicPicker* gps_picker_ = nullptr;
  srf_viz::qt::TopicPicker* color_picker_ = nullptr;
  std::string focus_;  // the robot shown
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QLabel* status_ = nullptr;
  std::array<QLabel*, 5> rates_{};         // core/iphone_report.hpp kStreams
  std::array<QPushButton*, 5> buttons_{};  // the same
  QLabel* turning_ = nullptr;
  QLabel* acceleration_ = nullptr;
  QLabel* bad_ = nullptr;
  QLabel* age_ = nullptr;
  QLabel* clock_ = nullptr;
  QLabel* position_ = nullptr;
  QWidget* tab_ = nullptr;
  QTimer* tab_timer_ = nullptr;
  QLabel* now_ = nullptr;
  srf_viz::qt::TimeChartView* chart_ = nullptr;
  srf_viz::qt::AttitudeView* attitude_ = nullptr;
  QLabel* video_ = nullptr;
  srf_engine::Subscription<srf_engine::msgs::Image> color_;  // while the tab is to be seen
  bool receiving_ = false;
};

// Adds the plugin as "iphone" (select it with --plugins …,iphone).
void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name = "iPhone", std::string node = "sensor_stream",
                        std::string imu_topic = "imu/data", std::string gps_topic = "gps/fix", std::string color_topic = "color_image/compressed");

}  // namespace iphone_srf::viz
