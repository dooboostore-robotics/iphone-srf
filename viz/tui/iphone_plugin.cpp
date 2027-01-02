#include "tui/iphone_plugin.hpp"

#include <utility>

#include "tui/iphone_page.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace iphone_srf::viz {

IphoneTuiPlugin::IphoneTuiPlugin(Iphones phones, std::string menu_key) : phones_(checked(std::move(phones))), menu_key_(std::move(menu_key)) {}
IphoneTuiPlugin::~IphoneTuiPlugin() = default;

void IphoneTuiPlugin::install(srf_viz::tui::App& app) {
  app.add_lang(IPHONE_SRF_LANG);
  std::vector<IphonesPage::Entry> entries;
  for (const auto& phone : phones_) {
    const auto& status = *statuses_.emplace_back(std::make_unique<srf_viz::core::DeviceStatus>(app.store(), phone.status_name()));
    entries.push_back({&status, phone.node()});
  }
  app.navigator().route("iphone", [entries, &app](const srf_viz::core::Params&) -> std::unique_ptr<srf_viz::tui::Page> {
    if (entries.size() == 1) return std::make_unique<IphonePage>(*entries[0].status, app, entries[0].node);
    return std::make_unique<IphonesPage>(entries, app);
  });
  app.window().main_menu().add<srf_viz::tui::GoMenu>(menu_key_, "iPhone", app.window(), [&app] { return app.navigator().make("iphone"); });
}

}  // namespace iphone_srf::viz
