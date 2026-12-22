#include "core/iphone_report.hpp"

#include <cstddef>
#include <string>

#include "srf_viz/core/models/diagnostics/device_status.hpp"
#include "srf_viz/core/models/diagnostics/diagnostics_row.hpp"

namespace iphone_srf::viz {

using srf_viz::core::Tone;

namespace {
std::string row(const std::string& label) {
  std::string out = label;
  // 한글 한 자 = 두 칸 (UTF-8 3바이트) — 칸 맞춤
  int width = 0;
  for (std::size_t i = 0; i < label.size(); ++i) {
    const auto c = static_cast<unsigned char>(label[i]);
    if ((c & 0xC0) == 0x80) continue;
    width += c >= 0xE0 ? 2 : 1;
  }
  for (; width < 13; ++width) out += ' ';
  return out;
}
}  // namespace

srf_viz::core::Lines IphoneReport::lines() const {
  const auto& status = status_;
  srf_viz::core::Lines lines;
  lines.push_back({status.name + "  " + (status.message.empty() ? std::string("-") : status.message),
                   srf_viz::core::DiagnosticsRow::level_tone(status.level), true});
  lines.push_back({""});
  const auto get = [&status](const char* key) { return srf_viz::core::DeviceStatus::value(status, key); };
  std::string rates;  // 켠 것만
  for (const auto& stream : kStreams) {
    if (const std::string rate = get(stream.rate); rate != "off" && rate != "-") rates += (rates.empty() ? "" : " · ") + std::string(stream.label) + " " + rate;
  }
  lines.push_back({row("초당 횟수") + (rates.empty() ? "-" : rates + " Hz"), Tone::Normal, true});
  lines.push_back({row("도는 빠르기") + get("angular_speed") + " °/s", Tone::Normal, true});
  lines.push_back({row("가속도") + get("acceleration") + " m/s²", Tone::Normal, true});
  const std::string bad = get("bad_messages");
  lines.push_back({row("깨진 메시지") + bad, bad == "0" || bad == "-" ? Tone::Good : Tone::Warn, true});
  lines.push_back({row("값 나이") + get("sample_age") + " s · 연결 " + get("connected"), Tone::Dim});
  return lines;
}

}  // namespace iphone_srf::viz
