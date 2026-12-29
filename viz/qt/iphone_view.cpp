#include "iphone_view.hpp"

#include <QCheckBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QStatusBar>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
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
#include "srf_engine/node.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/attitude_view.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/time_chart.hpp"
#include "srf_viz/qt/topic_picker.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_plugin.hpp"
#include "touch_pad.hpp"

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

// jpeg as it is; 16UC1 in mm: 0.2 m blue → 3.0 m red, not measured = black (the same colors as drawDepth of the web viewer)
QImage picture_of(const srf_engine::msgs::Image& image) {
  if (image.encoding == "jpeg") return QImage::fromData(image.data.data(), static_cast<int>(image.data.size()), "JPEG");
  const std::size_t width = image.width, height = image.height;
  if (image.encoding != "16UC1" || image.data.size() < width * height * 2) return {};
  QImage out(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB888);
  for (std::size_t y = 0; y < height; ++y) {
    auto* line = out.scanLine(static_cast<int>(y));
    for (std::size_t x = 0; x < width; ++x) {
      const std::size_t at = (y * width + x) * 2;
      const int mm = image.data[at] | image.data[at + 1] << 8;
      const double t = std::clamp((mm / 1000.0 - 0.2) / 2.8, 0.0, 1.0);
      for (int channel = 0; channel < 3; ++channel)
        line[x * 3 + static_cast<std::size_t>(channel)] = mm == 0 ? 0 : static_cast<uchar>(std::lround(std::clamp(1.5 - std::abs(4.0 * t - (3 - channel)), 0.0, 1.0) * 255.0));
    }
  }
  return out;
}

const char* level_color(int level) { return level <= 0 ? "#54d18c" : level == 1 ? "#ffb36b" : "#ff6b6b"; }

}  // namespace

// Written by the subscription callbacks (engine threads), read by the Qt timers.
struct IphoneView::State {
  std::mutex mutex;
  std::optional<srf_engine::msgs::DiagnosticStatus> status;
  Clock::time_point at{};
  std::optional<srf_engine::msgs::Quaternion> orientation;
  std::optional<Touch> touch;  // what the node says is pressed
  std::optional<srf_engine::msgs::NavSatFix> fix;
  Clock::time_point fix_at{};
  std::array<std::optional<srf_engine::msgs::Image>, 2> pictures;  // color and depth: the newest one not shown yet
  std::shared_ptr<srf_viz::core::TimeChart> chart = std::make_shared<srf_viz::core::TimeChart>();

  State() {
    using srf_viz::core::axis_lines;
    std::vector<srf_viz::core::TimeChartLine> rates;
    for (const auto& stream : kStreams)
      if (stream.color != 0) rates.push_back({stream.label, stream.color});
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
    touch.reset();
    fix.reset();
    chart->clear();
  }
  void on_status(double stamp, const srf_engine::msgs::DiagnosticStatus& next) {
    std::vector<double> rates;
    for (const auto& stream : kStreams) {
      if (stream.color == 0) continue;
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

IphoneView::IphoneView(srf_viz::qt::VizHost& host, IphoneOptions options) : host_(host), options_(std::move(options)), state_(std::make_shared<State>()) {}
IphoneView::~IphoneView() = default;

void IphoneView::listen() {
  diagnostics_ = host_.model().node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics",
      [state = state_, name = options_.status_name(), model = &host_.model()](const srf_engine::msgs::DiagnosticArray& array) {
        if (!model->from_focus()) return;  // 로봇 여럿: 창 아래 "보는 로봇" 의 보드 · 장치만
        for (const auto& status : array.status) {
          if (status.name == name) state->on_status(array.header.stamp, status);
        }
      },
      srf_engine::QOS_DEFAULT);
  touches_ = host_.model().node().subscribe<srf_engine::msgs::String>(
      options_.topic("touch"),
      [state = state_, model = &host_.model()](const srf_engine::msgs::String& message) {
        if (!model->from_focus()) return;
        const auto json = srf_engine::Json::parse(message.data);
        const std::lock_guard<std::mutex> lock(state->mutex);
        state->touch = json ? Touch::from_json(*json) : std::nullopt;
      },
      srf_engine::QOS_SENSOR_DATA);
  listen_imu(imu_picker_->topic().toStdString());
  listen_gps(gps_picker_->topic().toStdString());
  refresh_panel();
}

void IphoneView::stop() {
  diagnostics_.cancel();
  imu_.cancel();
  gps_.cancel();
  touches_.cancel();
  for (auto& picture : pictures_) picture.subscription.cancel();
}

void IphoneView::toggle(std::size_t stream) {
  const auto status = state_->current();
  const bool on = status && value(*status, kStreams[stream].rate, "off") != "off";
  srf_viz::qt::run_in_background(panel_, [&model = host_.model(), node = options_.node(), stream, on] {
    if (std::string error; !model.set_parameters(node, {{kStreams[stream].parameter, srf_engine::ParamValue{!on}}}, error)) throw std::runtime_error(error);
    return true;
  }, [this, stream, on](std::optional<bool> ok, const std::string& error) {
    host_.window().statusBar()->showMessage(
        QString("%1: %2").arg(QObject::tr(kStreams[stream].panel), ok ? (!on ? QObject::tr("iphone-srf.iphone.on") : QObject::tr("iphone-srf.iphone.off")) : QString::fromStdString(error)), 4000);
  });
}

void IphoneView::listen_imu(const std::string& topic) {
  imu_.cancel();
  if (!open_ || !imu_box_->isChecked()) return;
  imu_ = host_.model().node().subscribe<srf_engine::msgs::Imu>(
      topic,
      [state = state_, model = &host_.model()](const srf_engine::msgs::Imu& message) {
        if (model->from_focus()) state->on_imu(message);
      },
      srf_engine::QOS_SENSOR_DATA);
}

void IphoneView::listen_gps(const std::string& topic) {
  gps_.cancel();
  gps_ = host_.model().node().subscribe<srf_engine::msgs::NavSatFix>(
      topic,
      [state = state_, model = &host_.model()](const srf_engine::msgs::NavSatFix& message) {
        if (model->from_focus()) state->on_fix(message);
      },
      srf_engine::QOS_SENSOR_DATA);
}

srf_viz::qt::TopicPicker* IphoneView::add_picker(QGridLayout& grid, QWidget* panel, const char* label, const char* type, const char* topic, const char* key) {
  auto* picker = new srf_viz::qt::TopicPicker(
      host_.model(), {label, type, QString::fromStdString(options_.topic(topic)), QString::fromStdString((options_.prefix.empty() ? "iphone" : options_.prefix) + "." + key)}, panel);
  grid.addWidget(picker, grid.rowCount(), 0, 1, 2);
  return picker;
}

QWidget* IphoneView::make_panel(QWidget* parent) {
  panel_ = new QWidget(parent);
  auto* column = new QVBoxLayout(panel_);
  column->setContentsMargins(0, 0, 0, 0);
  if (!options_.prefix.empty()) column->addWidget(make_arrow(panel_));
  auto* panel = foldable_.emplace_back(new QWidget(panel_));
  column->addWidget(panel);
  auto* grid = new QGridLayout(panel);
  grid->setContentsMargins(0, 0, 0, 0);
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
  using srf_viz::i18n::tr_later;
  using srf_viz::qt::TopicPicker;
  imu_picker_ = add_picker(*grid, panel, tr_later("iphone-srf.iphone.imu_topic"), "sensor_msgs/Imu", "imu/data", "imu");
  QObject::connect(imu_picker_, &TopicPicker::changed, panel, [this](const QString& topic) { state_->chart->clear(); listen_imu(topic.toStdString()); });
  gps_picker_ = add_picker(*grid, panel, tr_later("iphone-srf.iphone.gps_topic"), "sensor_msgs/NavSatFix", "gps/fix", "gps");
  QObject::connect(gps_picker_, &TopicPicker::changed, panel, [this](const QString& topic) { state_->chart->clear(); listen_gps(topic.toStdString()); });
  pictures_[0].picker = add_picker(*grid, panel, tr_later("iphone-srf.iphone.color_topic"), "sensor_msgs/Image", "color_image/compressed", "color");
  pictures_[1].picker = add_picker(*grid, panel, tr_later("iphone-srf.iphone.depth_topic"), "sensor_msgs/Image", "depth_image", "depth");
  for (auto& picture : pictures_) QObject::connect(picture.picker, &TopicPicker::changed, panel, [this, &picture] { receive(picture, false); });  // refresh_view() starts again
  // Topics on/off: the node's parameters; the state comes back with the next diagnostics (~1 s)
  auto* buttons = new QGridLayout;
  for (std::size_t i = 0; i < kStreams.size(); ++i) {
    buttons_[i] = srf_viz::qt::say(new QPushButton(panel), kStreams[i].panel);
    srf_viz::qt::on_language(buttons_[i], [this, i] { buttons_[i]->setToolTip(QObject::tr("iphone-srf.iphone.parameter").arg(QString::fromStdString(options_.node()), kStreams[i].parameter)); });
    QObject::connect(buttons_[i], &QPushButton::clicked, panel, [this, i] { toggle(i); });
    buttons->addWidget(buttons_[i], static_cast<int>(i) / 3, static_cast<int>(i) % 3);  // all in one row would widen the dock
  }
  grid->addLayout(buttons, grid->rowCount(), 0, 1, 2);
  grid->setColumnStretch(1, 1);
  return panel_;
}

QToolButton* IphoneView::make_arrow(QWidget* parent) {
  auto* arrow = arrows_.emplace_back(new QToolButton(parent));
  arrow->setText(QString::fromStdString(options_.status_name()));
  arrow->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  arrow->setArrowType(Qt::DownArrow);
  arrow->setCursor(Qt::PointingHandCursor);
  arrow->setStyleSheet("QToolButton { border: 0; background: transparent; color: #e8eef8; font-weight: 600; padding: 2px 4px 2px 0; }");
  srf_viz::qt::on_language(arrow, [arrow] { arrow->setToolTip(QObject::tr("iphone-srf.iphone.fold_this_phone")); });
  QObject::connect(arrow, &QToolButton::clicked, arrow, [this] { set_open(!open_); });
  return arrow;
}

void IphoneView::set_open(bool open) {
  open_ = open;
  for (auto* arrow : arrows_) arrow->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
  for (auto* widget : foldable_) widget->setVisible(open);
  view_->setMaximumWidth(open ? QWIDGETSIZE_MAX : 200);  // the other phones get the room
  listen_imu(imu_picker_->topic().toStdString());
  refresh_view();
}

QCheckBox* IphoneView::add_pane(QHBoxLayout& row, const char* title, QWidget* content, int stretch) {
  auto* box = srf_viz::qt::say(new QCheckBox(content->parentWidget()), title);
  box->setChecked(true);
  srf_viz::qt::on_language(box, [box] { box->setToolTip(QObject::tr("iphone-srf.iphone.receive_on_this_page")); });
  auto* pane = new QVBoxLayout;
  pane->setSpacing(4);
  pane->addWidget(box);
  pane->addWidget(content, 1);
  row.addLayout(pane, stretch);
  return box;
}

QWidget* IphoneView::make_view(QWidget* parent) {
  view_ = new QWidget(parent);
  auto* column = new QVBoxLayout(view_);
  column->setContentsMargins(0, 0, 0, 0);
  column->setSpacing(0);
  auto* bar = new QFrame(view_);
  bar->setObjectName("deviceBar");
  bar->setStyleSheet("#deviceBar { background: #121821; border-bottom: 1px solid #263041; } #deviceBar QLabel { background: transparent; color: #8e9bb0; font-size: 12px; }");
  auto* tools = new QHBoxLayout(bar);
  tools->setContentsMargins(12, 6, 12, 6);
  tools->setSpacing(14);
  now_ = new QLabel(bar);
  now_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  tools->addWidget(make_arrow(bar));
  tools->addWidget(now_, 1);
  auto* row = new QWidget(view_);  // color, depth and how the phone is held
  row->setFixedHeight(250);
  auto* pictures = new QHBoxLayout(row);
  pictures->setContentsMargins(8, 8, 8, 8);
  for (auto& picture : pictures_) {
    picture.label = new QLabel("-", row);
    picture.label->setAlignment(Qt::AlignCenter);
    picture.label->setMinimumWidth(1);  // a picture must not widen the window
    picture.label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    picture.label->setStyleSheet("background: #000; color: #667286;");
    picture.box = add_pane(*pictures, kStreams[picture.slot + 1].panel, picture.label, 5);  // kStreams: imu, color, depth
  }
  attitude_ = new srf_viz::qt::AttitudeView({0.5, 1.0, 0.07}, row);
  imu_box_ = add_pane(*pictures, "IMU", attitude_, 3);
  QObject::connect(imu_box_, &QCheckBox::toggled, view_, [this] { listen_imu(imu_picker_->topic().toStdString()); });
  auto* touch = new QVBoxLayout;
  touch->setSpacing(4);
  touch->addWidget(srf_viz::qt::say(new QLabel(row), srf_viz::i18n::tr_later("iphone-srf.iphone.touch")));
  touch_ = new TouchPad(
      [this, source = QUuid::createUuid().toString(QUuid::Id128).toStdString()](const Touch& pressed) {  // source: one viewer at a time has the screen
        auto json = pressed.to_json();
        json["source"] = source;
        host_.model().node().publish(options_.topic("touch_input"), srf_engine::msgs::String{json.dump()}, srf_engine::QOS_KEEP_ALL);
      },
      row);
  touch->addWidget(touch_, 1);
  pictures->addLayout(touch, 2);
  chart_ = new TimeChartView(state_->chart, view_);
  tools->addWidget(chart_->controls());
  column->addWidget(bar);
  column->addWidget(row);
  column->addWidget(chart_, 1);
  column->addStretch(0);  // folded: the name stays at the top
  foldable_.insert(foldable_.end(), {row, chart_, chart_->controls()});
  return view_;
}

void IphoneView::receive(Picture& picture, bool wanted) {
  if (wanted == picture.receiving) return;
  picture.receiving = wanted;
  picture.subscription.cancel();
  picture.label->clear();
  picture.label->setText("-");
  if (!wanted) return;
  picture.subscription = host_.model().node().subscribe<srf_engine::msgs::Image>(
      picture.picker->topic().toStdString(),
      [state = state_, slot = picture.slot, model = &host_.model()](const srf_engine::msgs::Image& image) {
        if (!model->from_focus()) return;
        const std::lock_guard<std::mutex> lock(state->mutex);
        state->pictures[slot] = image;
      },
      srf_engine::QOS_SENSOR_DATA);
}

void IphoneView::refresh_view() {
  const auto status = state_->current();
  for (auto& picture : pictures_) receive(picture, view_->isVisible() && open_ && picture.box->isChecked() && status && value(*status, picture.rate, "off") != "off");
  if (!view_->isVisible()) return;
  std::optional<srf_engine::msgs::Quaternion> orientation;
  decltype(state_->pictures) arrived;
  std::optional<Touch> touch;
  {
    const std::lock_guard<std::mutex> lock(state_->mutex);
    orientation = state_->orientation;
    touch = state_->touch;
    arrived.swap(state_->pictures);
  }
  QString notice = QString::fromStdString(trouble(status, options_.status_name(), options_.node()));
  if (status && notice.isEmpty() && !imu_box_->isChecked()) notice = QObject::tr("iphone-srf.iphone.imu_not_received");
  if (status && notice.isEmpty() && imu_picker_->available() == false)
    notice = QObject::tr("iphone-srf.iphone.nobody_publishes_now_choose_another").arg(imu_picker_->topic(), "iPhone");
  const std::string touches = status ? value(*status, "touch_rate", "off") : "off";
  touch_->show_touch(touches == "off" ? std::nullopt : touch ? touch : Touch{});
  chart_->set_notice(notice);
  attitude_->set(notice.isEmpty() ? orientation : std::nullopt);
  now_->setText(status ? QString::fromStdString(status->message).toHtmlEscaped() : QString());
  for (const auto& picture : pictures_) {
    if (!picture.receiving || !arrived[picture.slot]) continue;
    if (const QImage image = picture_of(*arrived[picture.slot]); !image.isNull())
      picture.label->setPixmap(QPixmap::fromImage(image).scaled(picture.label->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
  }
}

void IphoneView::refresh_panel() {
  if (const std::string focus = host_.model().focus_robot(); focus != focus_) {  // several robots: show the one in focus
    focus_ = focus;
    state_->forget();
  }
  const auto status = state_->current();
  if (!status) {
    status_->setText("<span style='color:#8e9bb0'>" + QObject::tr("iphone-srf.iphone.no_data").arg(QString::fromStdString(options_.status_name()).toHtmlEscaped()) + "</span>");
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

}  // namespace iphone_srf::viz
