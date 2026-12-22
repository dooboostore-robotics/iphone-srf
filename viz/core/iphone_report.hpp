#pragma once
// iPhone 진단 항목 → 화면 줄: 데이터마다 초당 횟수 · 도는 빠르기 · 가속도 · 깨진 메시지 · 값 나이.
#include <array>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/presentation/line.hpp"

namespace iphone_srf::viz {

// 켜고 끌 수 있는 데이터: 진단 값 (초당 횟수, 끄면 "off") · 노드 파라미터 · 이름
struct Stream {
  const char* rate;
  const char* parameter;
  const char* label;
};
inline constexpr std::array<Stream, 4> kStreams{{{"imu_rate", "enable_imu", "IMU"},
                                                 {"color_rate", "enable_color", "컬러"},
                                                 {"depth_rate", "enable_depth", "깊이"},
                                                 {"pointcloud_rate", "enable_pointcloud", "점구름"}}};

class IphoneReport {
 public:
  explicit IphoneReport(srf_engine::msgs::DiagnosticStatus status) : status_(std::move(status)) {}
  // 첫 줄 = 이름 · 메시지 (수준 색), 그다음 값 줄들
  [[nodiscard]] srf_viz::core::Lines lines() const;

 private:
  srf_engine::msgs::DiagnosticStatus status_;
};

}  // namespace iphone_srf::viz
