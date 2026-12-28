#include "iphone_srf_qt_plugin.hpp"

#include <QDockWidget>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <mutex>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "core/iphone_report.hpp"
#include "srf_engine/math.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/attitude_view.hpp"
#include "srf_viz/qt/time_chart.hpp"
#include "srf_viz/qt/topic_picker.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/translator.hpp"

namespace iphone_srf::viz {

using srf_viz::qt::TimeChartView;

namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kNoData = std::chrono::seconds(3);
constexpr double kDegrees = 180.0 / std::numbers::pi;
enum Cell : std::size_t { kAcceleration, kTurning, kOrientation, kRate, kGpsError };

QLabel* add_row(QGridLayout& grid, QWidget* panel, const char* label) {
  const int row = grid.rowCount();
  grid.addWidget(srf_viz::qt::say(new QLabel(panel), label), row, 0);
  auto* value = new QLabel("-", panel);
  value->setTextInteractionFlags(Qt::TextSelectableByMouse);
  value->setWordWrap(true);
  grid.addWidget(value, row, 1);
  return value;
}

const char* level_color(int level) { return level <= 0 ? "#54d18c" : level == 1 ? "#ffb36b" : "#ff6b6b"; }

}  // namespace

// Written by the subscription callbacks (engine threads), read by the Qt timers.
struct IphoneQtPlugin::State {
  std::mutex mutex;
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  Clock::time_point at{};
  std::optional<srf_engine::msgs::Quaternion> orientation;
  std::optional<srf_engine::msgs::NavSatFix> fix;
  Clock::time_point fix_at{};
  std::vector<std::uint8_t> jpeg;  // the newest one not shown yet
  std::shared_ptr<srf_viz::core::TimeChart> chart = std::make_shared<srf_viz::core::TimeChart>();

  State() {
    using srf_viz::core::axis_lines;
    std::vector<srf_viz::core::TimeChartLine> rates;
    for (const auto& stream : kStreams) rates.push_back({stream.label, stream.color});
    chart->add_cell({.title = srf_viz::i18n::tr_later("iphone-srf.common.acceleration"), .unit = "m/s²", .lines = axis_lines(), .min_range = 2.0});
    chart->add_cell({.title = srf_viz::i18n::tr_later("iphone-srf.common.turning"), .unit = "°/s", .lines = axis_lines(), .min_range = 10.0, .digits = 1});
    chart->add_cell({.title = srf_viz::i18n::tr_later("iphone-srf.iphone.orientation"), .unit = "°", .lines = axis_lines("roll", "pitch", "yaw"), .min_range = 10.0, .wrap = 360.0, .digits = 1});
    chart->add_cell({.title = srf_viz::i18n::tr_later("iphone-srf.iphone.messages_per_second"), .unit = "Hz", .lines = std::move(rates), .gap = 3.0, .min_range = 10.0, .floor = 0.0, .digits = 1});
    chart->add_cell({.title = srf_viz::i18n::tr_later("iphone-srf.iphone.gps_error"), .unit = "m", .lines = {{srf_viz::i18n::tr_later("iphone-srf.iphone.sideways"), 0xcdd6e4}, {srf_viz::i18n::tr_later("iphone-srf.iphone.upward"), 0xf0b35a}}, .gap = 5.0, .min_range = 5.0, .floor = 0.0, .digits = 1, .optional = true});
  }
  std::optional<srf_engine::msgs::DiagnosticStatus> current() {  // not older than 3 s
    std::lock_guard<std::mutex> lock(mutex);
    return status && Clock::now() - at <= kNoData ? status : std::nullopt;
  }
  void forget() {
    std::lock_guard<std::mutex> lock(mutex);
    status.reset();
    orientation.reset();
    fix.reset();
    chart->clear();
  }
  void on_status(double stamp, const srf_engine::msgs::DiagnosticStatus& next) {
    std::vector<double> rates;
    for (const auto& stream : kStreams) {
      const std::string rate = value(next, stream.rate, "off");
      rates.push_back(rate == "off" ? std::numeric_limits<double>::quiet_NaN() : std::atof(rate.c_str()));
    }
    chart->push(kRate, stamp, std::move(rates), TimeChartView::now());
    std::lock_guard<std::mutex> lock(mutex);
    status = next;
    at = Clock::now();
  }
  void on_imu(const srf_engine::msgs::Imu& imu) {
    if (!current()) return;  // another device of this robot may use the same topic
    const double stamp = imu.header.stamp, wall = TimeChartView::now();
    const auto &a = imu.linear_acceleration, &w = imu.angular_velocity;
    const bool known = imu.orientation_covariance[0] >= 0.0;  // -1 = the phone gives no orientation
    chart->push(kAcceleration, stamp, {a.x, a.y, a.z}, wall);
    chart->push(kTurning, stamp, {w.x * kDegrees, w.y * kDegrees, w.z * kDegrees}, wall);
    const auto rpy = srf_engine::math::to_rpy(imu.orientation);
    chart->push(kOrientation, stamp, known ? std::vector{rpy.roll * kDegrees, rpy.pitch * kDegrees, rpy.yaw * kDegrees} : std::vector<double>{}, wall);
    std::lock_guard<std::mutex> lock(mutex);
    orientation = known ? std::optional(imu.orientation) : std::nullopt;
  }
  void on_fix(const srf_engine::msgs::NavSatFix& next) {
    if (!current()) return;
    const auto& c = next.position_covariance;
    chart->push(kGpsError, next.header.stamp, next.position_covariance_type == 0 ? std::vector<double>{} : std::vector{std::sqrt((c[0] + c[4]) / 2.0), std::sqrt(c[8])}, TimeChartView::now());
    std::lock_guard<std::mutex> lock(mutex);
    fix = next;
    fix_at = Clock::now();
  }
  QString place() {
    std::lock_guard<std::mutex> lock(mutex);
    if (!fix || Clock::now() - fix_at > std::chrono::seconds(5)) return "-";
    if (fix->status.status < 0) return QObject::tr("iphone-srf.iphone.no_fix");
    return QString("%1, %2").arg(fix->latitude, 0, 'f', 6).arg(fix->longitude, 0, 'f', 6) + (std::isfinite(fix->altitude) ? QString(" · %1 m").arg(fix->altitude, 0, 'f', 1) : QString());
  }
};

IphoneQtPlugin::IphoneQtPlugin(std::string status_name, std::string node, std::string imu_topic, std::string gps_topic, std::string color_topic)
    : VizPlugin({"iphone", "iPhone", "1.0", {"diagnostics"}}),
      status_name_(std::move(status_name)),
      node_(std::move(node)),
      imu_topic_(std::move(imu_topic)),
      gps_topic_(std::move(gps_topic)),
      color_topic_(std::move(color_topic)),
      state_(std::make_shared<State>()) {}

void IphoneQtPlugin::toggle(std::size_t stream) {
  const auto status = state_->current();
  const bool on = status && value(*status, kStreams[stream].rate, "off") != "off";
  srf_viz::qt::run_in_background(dock_, [&model = host_->model(), node = node_, stream, on] {
    if (std::string error; !model.set_parameters(node, {{kStreams[stream].parameter, srf_engine::ParamValue{!on}}}, error)) throw std::runtime_error(error);
    return true;
  }, [this, stream, on](std::optional<bool> ok, const std::string& error) {
    host_->window().statusBar()->showMessage(
        QString("%1: %2").arg(QObject::tr(kStreams[stream].panel), ok ? (!on ? QObject::tr("iphone-srf.iphone.on") : QObject::tr("iphone-srf.iphone.off")) : QString::fromStdString(error)), 4000);
  });
}

void IphoneQtPlugin::initialize(srf_viz::qt::VizHost& host) {
  host_ = &host;
  host.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_, name = status_name_, model = &host.model()](const srf_engine::msgs::DiagnosticArray& array) {
        if (!model->from_focus()) return;  // 로봇 여럿: 창 아래 "보는 로봇" 의 보드 · 장치만
        for (const auto& status : array.status) {
          if (status.name == name) state->on_status(array.header.stamp, status);
        }
      },
      srf_engine::QOS_DEFAULT);
  add_dock();
  add_tab();
  listen_imu(imu_picker_->topic().toStdString());
  listen_gps(gps_picker_->topic().toStdString());
  timer_ = new QTimer(dock_);
  QObject::connect(timer_, &QTimer::timeout, dock_, [this] { refresh(); });
  timer_->start(200);
  tab_timer_ = new QTimer(tab_);
  QObject::connect(tab_timer_, &QTimer::timeout, tab_, [this] { refresh_tab(); });
  tab_timer_->start(50);
  refresh();
}

void IphoneQtPlugin::listen_imu(const std::string& topic) {
  imu_.cancel();
  imu_ = host_->model().node().subscribe<srf_engine::msgs::Imu>(
      topic,
      [state = state_, model = &host_->model()](const srf_engine::msgs::Imu& message) {
        if (model->from_focus()) state->on_imu(message);
      },
      srf_engine::QOS_SENSOR_DATA);
}

void IphoneQtPlugin::listen_gps(const std::string& topic) {
  gps_.cancel();
  gps_ = host_->model().node().subscribe<srf_engine::msgs::NavSatFix>(
      topic,
      [state = state_, model = &host_->model()](const srf_engine::msgs::NavSatFix& message) {
        if (model->from_focus()) state->on_fix(message);
      },
      srf_engine::QOS_SENSOR_DATA);
}

void IphoneQtPlugin::add_dock() {
  dock_ = new QDockWidget("iPhone", &host_->window());
  dock_->setObjectName("iphoneDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(8, 8, 8, 8);
  grid->setHorizontalSpacing(8);
  grid->setVerticalSpacing(3);
  status_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.iphone.status"));
  for (std::size_t i = 0; i < kStreams.size(); ++i) rates_[i] = add_row(*grid, panel, kStreams[i].panel);
  turning_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.common.turning"));
  acceleration_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.common.acceleration"));
  bad_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.common.bad_messages"));
  age_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.common.sample_age"));
  clock_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.common.clock_offset"));
  position_ = add_row(*grid, panel, srf_viz::i18n::tr_later("iphone-srf.iphone.position"));
  imu_picker_ = new srf_viz::qt::TopicPicker(host_->model(), {srf_viz::i18n::tr_later("iphone-srf.iphone.imu_topic"), "sensor_msgs/Imu", QString::fromStdString(imu_topic_), "iphone.imu"}, panel);
  QObject::connect(imu_picker_, &srf_viz::qt::TopicPicker::changed, dock_, [this](const QString& topic) { state_->chart->clear(); listen_imu(topic.toStdString()); });
  grid->addWidget(imu_picker_, grid->rowCount(), 0, 1, 2);
  gps_picker_ = new srf_viz::qt::TopicPicker(host_->model(), {srf_viz::i18n::tr_later("iphone-srf.iphone.gps_topic"), "sensor_msgs/NavSatFix", QString::fromStdString(gps_topic_), "iphone.gps"}, panel);
  QObject::connect(gps_picker_, &srf_viz::qt::TopicPicker::changed, dock_, [this](const QString& topic) { state_->chart->clear(); listen_gps(topic.toStdString()); });
  grid->addWidget(gps_picker_, grid->rowCount(), 0, 1, 2);
  color_picker_ = new srf_viz::qt::TopicPicker(host_->model(), {srf_viz::i18n::tr_later("iphone-srf.iphone.color_topic"), "sensor_msgs/Image", QString::fromStdString(color_topic_), "iphone.color"}, panel);
  QObject::connect(color_picker_, &srf_viz::qt::TopicPicker::changed, dock_, [this](const QString& topic) {
    (void)topic;
    color_.cancel();
    receiving_ = false;  // refresh_tab() starts again
  });
  grid->addWidget(color_picker_, grid->rowCount(), 0, 1, 2);
  // Topics on/off: the node's parameters; the state comes back with the next diagnostics (~1 s)
  auto* buttons = new QGridLayout;
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    buttons_[i] = srf_viz::qt::say(new QPushButton(panel), kStreams[i].panel);
    srf_viz::qt::on_language(buttons_[i], [this, i] { buttons_[i]->setToolTip(QObject::tr("iphone-srf.iphone.parameter").arg(QString::fromStdString(node_), kStreams[i].parameter)); });
    QObject::connect(buttons_[i], &QPushButton::clicked, dock_, [this, i] { toggle(i); });
    buttons->addWidget(buttons_[i], static_cast<int>(i) / 3, static_cast<int>(i) % 3);  // all in one row would widen the dock
  }
  grid->addLayout(buttons, grid->rowCount(), 0, 1, 2);
  grid->setColumnStretch(1, 1);
  grid->setRowStretch(grid->rowCount(), 1);  // rows at the top, not spread over the dock
  dock_->setWidget(panel);
  host_->add_dock(dock_, Qt::RightDockWidgetArea);
}

void IphoneQtPlugin::add_tab() {
  tab_ = new QWidget;
  auto* column = new QVBoxLayout(tab_);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(0);
  auto* bar = new QFrame(tab_);
  bar->setObjectName("deviceBar");
  bar->setStyleSheet("#deviceBar { background: #121821; border-bottom: 1px solid #263041; } #deviceBar QLabel { background: transparent; color: #8e9bb0; font-size: 12px; }");
  auto* tools = new QHBoxLayout(bar);
  tools->setContentsMargins(12, 6, 12, 6);
  tools->setSpacing(14);
  auto* title = new QLabel("<b style='color:#e8eef8'>iPhone</b>", bar);
  now_ = new QLabel(bar);
  now_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  tools->addWidget(title);
  tools->addWidget(now_, 1);
  auto* content = new QHBoxLayout;
  content->setContentsMargins(0, 0, 0, 0);
  content->setSpacing(0);
  chart_ = new TimeChartView(state_->chart, tab_);
  tools->addWidget(chart_->controls());
  content->addWidget(chart_, 1);
  auto* side = new QWidget(tab_);
  side->setFixedWidth(260);
  auto* pictures = new QVBoxLayout(side);
  pictures->setContentsMargins(8, 8, 8, 8);
  attitude_ = new srf_viz::qt::AttitudeView({0.5, 1.0, 0.07}, side);
  attitude_->setFixedHeight(244);
  pictures->addWidget(attitude_);
  video_ = new QLabel(side);
  video_->setAlignment(Qt::AlignCenter);
  video_->hide();
  pictures->addWidget(video_);
  pictures->addStretch(1);
  content->addWidget(side);
  column->addWidget(bar);
  column->addLayout(content, 1);
  host_->add_tab(tab_, "iPhone");
}

void IphoneQtPlugin::shutdown() {
  if (timer_ != nullptr) timer_->stop();
  if (tab_timer_ != nullptr) tab_timer_->stop();
  imu_.cancel();
  gps_.cancel();
  color_.cancel();
}

void IphoneQtPlugin::refresh_tab() {
  const auto status = state_->current();
  // The picture is heavy on Wi-Fi: received only while the tab is to be seen and the phone sends it
  const std::string color = status ? value(*status, "color_rate", "off") : "off";
  if (const bool wanted = tab_->isVisible() && color != "off"; wanted != receiving_) {
    receiving_ = wanted;
    video_->setVisible(wanted);
    color_.cancel();
    if (wanted) {
      color_ = host_->model().node().subscribe<srf_engine::msgs::Image>(
          color_picker_->topic().toStdString(),
          [state = state_, model = &host_->model()](const srf_engine::msgs::Image& image) {
            if (!model->from_focus() || image.encoding != "jpeg") return;
            std::lock_guard<std::mutex> lock(state->mutex);
            state->jpeg = image.data;
          },
          srf_engine::QOS_SENSOR_DATA);
    }
  }
  if (!tab_->isVisible()) return;
  std::optional<srf_engine::msgs::Quaternion> orientation;
  std::vector<std::uint8_t> jpeg;
  {
    std::lock_guard<std::mutex> lock(state_->mutex);
    orientation = state_->orientation;
    jpeg.swap(state_->jpeg);
  }
  QString notice = QString::fromStdString(trouble(status, status_name_, node_));
  if (status && notice.isEmpty() && imu_picker_->available() == false)
    notice = QObject::tr("iphone-srf.iphone.nobody_publishes_now_choose_another").arg(imu_picker_->topic(), "iPhone");
  chart_->set_notice(notice);
  attitude_->set(notice.isEmpty() ? orientation : std::nullopt);
  now_->setText(status ? QString::fromStdString(status->message).toHtmlEscaped() : QString());
  if (QPixmap picture; !jpeg.empty() && picture.loadFromData(jpeg.data(), static_cast<unsigned>(jpeg.size()), "JPEG")) {
    video_->setPixmap(picture.scaledToWidth(244, Qt::SmoothTransformation));
  }
}

void IphoneQtPlugin::refresh() {
  if (const std::string focus = host_->model().focus_robot(); focus != focus_) {  // several robots: show the one in focus
    focus_ = focus;
    state_->forget();
  }
  const auto status = state_->current();
  if (!status) {
    status_->setText("<span style='color:#8e9bb0'>" + QObject::tr("iphone-srf.iphone.no_data").arg(QString::fromStdString(status_name_).toHtmlEscaped()) + "</span>");
    for (QLabel* label : rates_) label->setText("-");
    for (QLabel* label : {turning_, acceleration_, bad_, age_, clock_, position_}) label->setText("-");
    return;
  }
  const auto get = [&status](const char* key) { return QString::fromStdString(value(*status, key)); };
  status_->setText(QString("<span style='color:%1'>%2</span>")
                       .arg(level_color(status->level), QString::fromStdString(status->message.empty() ? "-" : status->message).toHtmlEscaped()));
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    const QString rate = get(kStreams[i].rate);
    rates_[i]->setText(rate == "off" ? QObject::tr("iphone-srf.iphone.off") : QString("<b>%1 Hz</b>").arg(rate));
    buttons_[i]->setText((rate == "off" ? QObject::tr("iphone-srf.iphone.on_2") : QObject::tr("iphone-srf.iphone.off_2")).arg(QObject::tr(kStreams[i].panel)));
  }
  turning_->setText(QString("<b>%1 °/s</b>").arg(get("angular_speed")));
  acceleration_->setText(QString("<b>%1 m/s²</b>").arg(get("acceleration")));
  bad_->setText(get("bad_messages"));
  age_->setText(QObject::tr("iphone-srf.iphone.s_connected").arg(get("sample_age"), get("connected")));
  const QString clock = get("clock_offset");
  clock_->setText(clock == "-" ? clock : QString("%1 s").arg(clock.toDouble(), 0, 'f', 3));
  position_->setText(get("gps_rate") == "off" ? QObject::tr("iphone-srf.iphone.off") : state_->place());
}

void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, std::string status_name, std::string node, std::string imu_topic, std::string gps_topic, std::string color_topic) {
  registry.add("iphone", [status_name, node, imu_topic, gps_topic, color_topic] { return std::make_unique<IphoneQtPlugin>(status_name, node, imu_topic, gps_topic, color_topic); });
}

}  // namespace iphone_srf::viz
