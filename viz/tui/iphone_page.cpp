#include "tui/iphone_page.hpp"

#include <utility>

#include "core/iphone_report.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/toggle_item.hpp"

namespace iphone_srf::viz {

using namespace srf_engine::msgs::rcl_interfaces;

IphonePage::IphonePage(const srf_viz::core::DeviceStatus& status, srf_viz::tui::App& app, std::string node)
    : Menu("iPhone", Place::Main), status_(status), app_(app), node_(std::move(node)) {
  int key = 0;
  for (const auto& stream : kStreams) {
    const auto on = [this, stream] {  // 상태는 다음 diagnostics (약 1 초) 에 돌아온다
      const auto now = status_.current();
      const std::string rate = now ? srf_viz::core::DeviceStatus::value(*now, stream.rate, "off") : "off";
      return rate != "off";
    };
    add<srf_viz::tui::ToggleItem>(std::to_string(++key), srf_viz::i18n::tr_later(stream.label), on, [this, stream](bool next) { enable(stream.parameter, srf_viz::tr(stream.label), next); });
  }
}

void IphonePage::enable(const std::string& parameter, const std::string& label, bool on) {
  SetParametersRequest request;
  request.parameters.push_back({parameter, srf_engine::parameter_value_message(on)});
  const std::string what = on ? srf_viz::i18n::text("iphone-srf.iphone.on_3", label.c_str()) : srf_viz::i18n::text("iphone-srf.iphone.off_3", label.c_str());
  app_.ui().run(what, app_.bus().call<SetParametersRequest, SetParametersResponse>(node_ + "/set_parameters", std::move(request)), lifetime_.guard(),
                [this, what](const SetParametersResponse& response) {
                  if (response.results.empty() || response.results[0].successful) return;
                  app_.ui().toast(srf_viz::i18n::text("iphone-srf.iphone.failed", what.c_str(), response.results[0].reason.c_str()), srf_viz::core::Tone::Error);
                });
}

srf_viz::tui::Lines IphonePage::center_lines() {
  const auto status = status_.current();
  if (!status) return {{status_.name() + srf_viz::tr("iphone-srf.iphone.no_data_not_in_diagnostics"), srf_viz::core::Tone::Dim}};
  return IphoneReport(*status).lines();
}

}  // namespace iphone_srf::viz
