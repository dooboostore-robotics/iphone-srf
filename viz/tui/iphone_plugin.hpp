#pragma once
// iphone-srf 기능 (터미널): diagnostics 의 "iPhone" 항목을 지켜보고, 경로 "iphone" 로 IphonePage, 메인 메뉴 한 줄.
// status_name = 노드의 진단 이름, node = 켜고 끌 노드 이름, menu_key = 메인 메뉴 키.
#include <memory>
#include <string>

#include "srf_viz/tui/plugin.hpp"

namespace srf_viz::core {
class DeviceStatus;
}

namespace iphone_srf::viz {

class IphoneTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  explicit IphoneTuiPlugin(std::string status_name = "iPhone", std::string node = "sensor_stream", std::string menu_key = "y");
  ~IphoneTuiPlugin() override;
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"iphone", "iPhone"}; }
  void install(srf_viz::tui::App& app) override;

 private:
  std::string status_name_;
  std::string node_;
  std::string menu_key_;
  std::unique_ptr<srf_viz::core::DeviceStatus> status_;
};

}  // namespace iphone_srf::viz
