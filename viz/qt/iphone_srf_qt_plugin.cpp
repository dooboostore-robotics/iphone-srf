#include "iphone_srf_qt_plugin.hpp"

#include <QDockWidget>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <memory>
#include <utility>

#include "iphone_view.hpp"

namespace iphone_srf::viz {

IphoneQtPlugin::IphoneQtPlugin(Iphones phones) : VizPlugin({"iphone", "iPhone", "1.0", {"diagnostics"}}), options_(checked(std::move(phones))) {}
IphoneQtPlugin::~IphoneQtPlugin() = default;

void IphoneQtPlugin::initialize(srf_viz::qt::VizHost& host) {
  host.add_lang(IPHONE_SRF_LANG);
  auto* tab = new QWidget;
  auto* side_by_side = new QHBoxLayout(tab);
  side_by_side->setContentsMargins(0, 0, 0, 0);
  side_by_side->setSpacing(1);

  auto* dock = new QDockWidget("iPhone", &host.window());
  dock->setObjectName("iphoneDock");
  dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget;
  auto* column = new QVBoxLayout(panel);
  column->setContentsMargins(8, 8, 8, 8);
  column->setSpacing(14);

  for (const auto& options : options_) {
    auto& phone = *phones_.emplace_back(std::make_unique<IphoneView>(host, options));
    side_by_side->addWidget(phone.make_view(tab), 1);
    column->addWidget(phone.make_panel(panel));
    phone.listen();
  }
  column->addStretch(1);  // rows at the top, not spread over the dock
  dock->setWidget(panel);
  host.add_dock(dock, Qt::RightDockWidgetArea);
  host.add_tab(tab, "iPhone");

  timer_ = new QTimer(dock);
  QObject::connect(timer_, &QTimer::timeout, dock, [this] {
    for (const auto& phone : phones_) phone->refresh_panel();
  });
  timer_->start(200);
  tab_timer_ = new QTimer(tab);
  QObject::connect(tab_timer_, &QTimer::timeout, tab, [this] {
    for (const auto& phone : phones_) phone->refresh_view();
  });
  tab_timer_->start(50);
}

void IphoneQtPlugin::shutdown() {
  if (timer_ != nullptr) timer_->stop();
  if (tab_timer_ != nullptr) tab_timer_->stop();
  for (const auto& phone : phones_) phone->stop();
}

void register_qt_plugin(srf_viz::qt::VizPluginRegistry& registry, Iphones phones) {
  registry.add("iphone", [phones = checked(std::move(phones))] { return std::make_unique<IphoneQtPlugin>(phones); });
}

}  // namespace iphone_srf::viz
