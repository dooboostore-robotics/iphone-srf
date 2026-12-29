#pragma once
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <map>
#include <optional>

#include "iphone_srf/touch.hpp"

namespace iphone_srf::viz {

// The screen of a phone, to be pressed with the mouse or with fingers. It draws what the node says is pressed, by whomever.
class TouchPad final : public QWidget {
 public:
  // press: called when something changes, and every 0.1 s while pressed (a node that hears nothing takes the fingers away)
  TouchPad(std::function<void(const Touch&)> press, QWidget* parent);

  void show_touch(std::optional<Touch> touch);  // nullopt = touches are off
  void lift();                                  // takes all fingers away
  [[nodiscard]] QSize sizeHint() const override { return {100, 216}; }

 protected:
  bool event(QEvent* event) override;
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent*) override { lift(); }
  void hideEvent(QHideEvent*) override { lift(); }

 private:
  [[nodiscard]] QRectF screen() const;  // the largest one of the phone's shape in the widget
  void set(int finger, const QPointF& at);
  void send();

  const std::function<void(const Touch&)> press_;
  std::map<int, TouchPoint> fingers_;  // pressed here, by Qt's number of the finger. The mouse is finger 0
  std::optional<Touch> shown_;
  QTimer repeat_;
};

}  // namespace iphone_srf::viz
