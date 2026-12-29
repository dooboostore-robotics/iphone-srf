#pragma once

#include <QString>

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "core/iphone_options.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/topic/subscription.hpp"

class QCheckBox;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QToolButton;
class QWidget;

namespace srf_viz::qt {
class AttitudeView;
class TimeChartView;
class TopicPicker;
class VizHost;
}  // namespace srf_viz::qt

namespace iphone_srf::viz {

class TouchPad;

// One phone (SensorStreamNode) in the Qt viewer: it reads what the node publishes under its prefix.
//   make_view: its part of the main tab — graphs of the IMU (acceleration, turning speed, orientation), of the GPS error (once there is a fix) and of how often
//     each kind of data arrives, the phone's attitude, and its color and depth picture (received only while the tab is to be seen and the switch is on).
//     The arrow at its name folds the phone here and in the dock; a folded phone receives neither pictures nor its IMU.
//     Beside them the phone's screen, to be pressed here (touch_pad.hpp).
//     A box above each says whether this window receives it; off = unsubscribed, the phone goes on sending to others.
//   make_panel: its part of the dock — the diagnostics status (level, message, rates, turning speed, acceleration, bad messages, sample age, clock offset,
//     position), the topics to read and one on/off button per kind of data (the node's enable_* parameters).
class IphoneView {
 public:
  IphoneView(srf_viz::qt::VizHost& host, IphoneOptions options);
  ~IphoneView();
  IphoneView(const IphoneView&) = delete;
  IphoneView& operator=(const IphoneView&) = delete;

  [[nodiscard]] QWidget* make_view(QWidget* parent);
  [[nodiscard]] QWidget* make_panel(QWidget* parent);
  void listen();  // after both were made
  void refresh_view();
  void refresh_panel();
  void stop();

 private:
  struct State;
  struct Picture {  // heavy on Wi-Fi: received only while it is wanted
    const char* rate;       // diagnostics key
    std::size_t slot;       // in State::pictures
    QLabel* label = nullptr;
    QCheckBox* box = nullptr;
    srf_viz::qt::TopicPicker* picker = nullptr;
    srf_engine::Subscription<srf_engine::msgs::Image> subscription{};
    bool receiving = false;
  };
  void listen_imu(const std::string& topic);
  void listen_gps(const std::string& topic);
  void receive(Picture& picture, bool wanted);
  void toggle(std::size_t stream);
  void set_open(bool open);
  [[nodiscard]] QToolButton* make_arrow(QWidget* parent);
  QCheckBox* add_pane(QHBoxLayout& row, const char* title, QWidget* content, int stretch);
  srf_viz::qt::TopicPicker* add_picker(QGridLayout& grid, QWidget* panel, const char* label, const char* type, const char* topic, const char* key);

  srf_viz::qt::VizHost& host_;
  const IphoneOptions options_;
  std::shared_ptr<State> state_;
  srf_engine::Subscription<srf_engine::msgs::DiagnosticArray> diagnostics_;
  srf_engine::Subscription<srf_engine::msgs::Imu> imu_;
  srf_engine::Subscription<srf_engine::msgs::NavSatFix> gps_;
  srf_engine::Subscription<srf_engine::msgs::String> touches_;
  srf_viz::qt::TopicPicker* imu_picker_ = nullptr;
  srf_viz::qt::TopicPicker* gps_picker_ = nullptr;
  std::string focus_;  // the robot shown
  bool open_ = true;
  std::vector<QToolButton*> arrows_;    // at the name in the tab and in the dock
  std::vector<QWidget*> foldable_;      // all below the names
  QWidget* panel_ = nullptr;
  QLabel* status_ = nullptr;
  std::array<QLabel*, 6> rates_{};         // core/iphone_report.hpp kStreams
  std::array<QPushButton*, 6> buttons_{};  // the same
  QLabel* turning_ = nullptr;
  QLabel* acceleration_ = nullptr;
  QLabel* bad_ = nullptr;
  QLabel* age_ = nullptr;
  QLabel* clock_ = nullptr;
  QLabel* position_ = nullptr;
  QWidget* view_ = nullptr;
  QLabel* now_ = nullptr;
  srf_viz::qt::TimeChartView* chart_ = nullptr;
  srf_viz::qt::AttitudeView* attitude_ = nullptr;
  QCheckBox* imu_box_ = nullptr;
  TouchPad* touch_ = nullptr;
  std::array<Picture, 2> pictures_{{{"color_rate", 0}, {"depth_rate", 1}}};
};

}  // namespace iphone_srf::viz
