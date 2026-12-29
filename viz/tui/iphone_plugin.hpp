#pragma once
// iphone-srf 기능 (터미널): 폰마다 diagnostics 의 자기 항목을 지켜본다. 메인 메뉴 한 줄 → 폰이 하나면 그 IphonePage, 여럿이면 고르는 목록 (IphonesPage).
// menu_key = 탭의 이름 (다른 탭과 달라야 한다).   IphoneTuiPlugin({{.prefix = "iphone_left"}, {.prefix = "iphone_right"}})
#include <memory>
#include <string>
#include <vector>

#include "core/iphone_options.hpp"
#include "srf_viz/tui/plugin.hpp"

namespace srf_viz::core {
class DeviceStatus;
}

namespace iphone_srf::viz {

class IphoneTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  explicit IphoneTuiPlugin(Iphones phones = {{}}, std::string menu_key = "y");
  ~IphoneTuiPlugin() override;
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"iphone", "iPhone"}; }
  void install(srf_viz::tui::App& app) override;

 private:
  Iphones phones_;
  std::string menu_key_;
  std::vector<std::unique_ptr<srf_viz::core::DeviceStatus>> statuses_;  // phones_ 와 같은 차례
};

}  // namespace iphone_srf::viz
