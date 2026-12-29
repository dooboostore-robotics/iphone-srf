#include "touch_pad.hpp"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTouchEvent>

#include <algorithm>
#include <utility>

namespace iphone_srf::viz {

TouchPad::TouchPad(std::function<void(const Touch&)> press, QWidget* parent) : QWidget(parent), press_(std::move(press)) {
  setAttribute(Qt::WA_AcceptTouchEvents);
  setCursor(Qt::CrossCursor);
  setMinimumWidth(96);
  repeat_.setInterval(100);
  QObject::connect(&repeat_, &QTimer::timeout, this, [this] { send(); });
}

QRectF TouchPad::screen() const {
  const Touch area;
  const double scale = std::min((width() - 2.0) / area.width, (height() - 2.0) / area.height);
  const QSizeF size(area.width * scale, area.height * scale);
  return {QPointF((width() - size.width()) / 2.0, (height() - size.height()) / 2.0), size};
}

void TouchPad::show_touch(std::optional<Touch> touch) {
  if (!touch) lift();
  shown_ = std::move(touch);
  update();
}

void TouchPad::lift() {
  if (fingers_.empty()) return;
  fingers_.clear();
  send();
}

void TouchPad::set(int finger, const QPointF& at) {
  const QRectF area = screen();
  const Touch size;
  const auto [entry, down] = fingers_.try_emplace(finger);
  if (down) {
    const auto used = [&](std::int64_t id) { return std::any_of(fingers_.begin(), fingers_.end(), [&](const auto& other) { return other.first != finger && other.second.id == id; }); };
    while (used(entry->second.id)) ++entry->second.id;
  }
  entry->second.x = std::clamp((at.x() - area.left()) / area.width(), 0.0, 1.0) * size.width;
  entry->second.y = std::clamp((at.y() - area.top()) / area.height(), 0.0, 1.0) * size.height;
}

void TouchPad::send() {
  Touch touch;
  for (const auto& [finger, point] : fingers_) touch.points.push_back(point);
  press_(touch);
  fingers_.empty() ? repeat_.stop() : repeat_.start();
}

bool TouchPad::event(QEvent* event) {
  switch (event->type()) {
    case QEvent::TouchBegin:
      if (!shown_) return false;
      [[fallthrough]];
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
      for (const auto& point : static_cast<QTouchEvent*>(event)->points()) {
        if (point.state() == QEventPoint::Released) fingers_.erase(point.id());
        else if (point.state() != QEventPoint::Stationary) set(point.id(), point.position());
      }
      send();
      event->accept();  // no mouse events for these fingers
      return true;
    case QEvent::TouchCancel:
    case QEvent::WindowDeactivate:
      lift();
      break;
    default: break;
  }
  return QWidget::event(event);
}

void TouchPad::mousePressEvent(QMouseEvent* event) {
  if (event->button() != Qt::LeftButton || !shown_ || !screen().contains(event->position())) return;
  set(0, event->position());
  send();
}

void TouchPad::mouseMoveEvent(QMouseEvent* event) {
  if (fingers_.empty()) return;
  set(0, event->position());
  send();
}

void TouchPad::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  if (!shown_) painter.setOpacity(0.35);
  const QRectF area = screen();
  painter.setPen(QPen(QColor("#4a5a72"), 1.5));
  painter.setBrush(QColor("#121821"));
  painter.drawRoundedRect(area, 12, 12);
  if (!shown_) return;
  painter.setPen(QPen(QColor("#9ccbff"), 2));
  painter.setBrush(QColor(74, 163, 255, 153));
  for (const auto& point : shown_->points) painter.drawEllipse(area.topLeft() + QPointF(point.x / shown_->width * area.width(), point.y / shown_->height * area.height()), 9, 9);
}

}  // namespace iphone_srf::viz
