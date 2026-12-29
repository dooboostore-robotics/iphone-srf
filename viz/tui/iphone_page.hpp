#pragma once
// iPhone 탭 (Menu): 가운데 큰 보기 = 보는 로봇의 iPhone 진단 값 (3 초 넘게 소식이 없으면 "데이터 없음"). 메뉴 = 데이터마다 켜고 끄기 (노드 파라미터 enable_*).
#include <string>
#include <vector>

#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::core {
class DeviceStatus;
}
namespace srf_viz::tui {
class App;
}

namespace iphone_srf::viz {

class IphonePage final : public srf_viz::tui::Menu {
 public:
  IphonePage(const srf_viz::core::DeviceStatus& status, srf_viz::tui::App& app, std::string node);
  [[nodiscard]] srf_viz::tui::Lines center_lines() override;

 private:
  void enable(const std::string& parameter, const std::string& label, bool on);

  const srf_viz::core::DeviceStatus& status_;
  srf_viz::tui::App& app_;
  std::string node_;
  srf_viz::core::Lifetime lifetime_;
};

// 폰 여럿: 가운데 = 모든 폰의 값을 차례로, 메뉴 = 폰마다 한 줄 → 그 폰의 IphonePage
class IphonesPage final : public srf_viz::tui::Menu {
 public:
  struct Entry {
    const srf_viz::core::DeviceStatus* status;
    std::string node;
  };
  IphonesPage(std::vector<Entry> phones, srf_viz::tui::App& app);
  [[nodiscard]] srf_viz::tui::Lines center_lines() override;

 private:
  std::vector<Entry> phones_;
};

}  // namespace iphone_srf::viz
