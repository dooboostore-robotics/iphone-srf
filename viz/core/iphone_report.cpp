#include "core/iphone_report.hpp"

#include <cstddef>
#include <string>

#include "srf_viz/core/i18n.hpp"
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
    if (const std::string rate = get(stream.rate); rate != "off" && rate != "-") rates += (rates.empty() ? "" : " · ") + std::string(srf_viz::tr(stream.label)) + " " + rate;
  }
  lines.push_back({row(srf_viz::tr("iphone-srf.iphone_report.per_second")) + (rates.empty() ? "-" : rates + " Hz"), Tone::Normal, true});
  lines.push_back({row(srf_viz::tr("iphone-srf.common.turning")) + get("angular_speed") + " °/s", Tone::Normal, true});
  lines.push_back({row(srf_viz::tr("iphone-srf.common.acceleration")) + get("acceleration") + " m/s²", Tone::Normal, true});
  const std::string bad = get("bad_messages");
  lines.push_back({row(srf_viz::tr("iphone-srf.common.bad_messages")) + bad, bad == "0" || bad == "-" ? Tone::Good : Tone::Warn, true});
  lines.push_back({row(srf_viz::tr("iphone-srf.common.sample_age")) + srf_viz::i18n::text("iphone-srf.common.s_connected", get("sample_age").c_str(), get("connected").c_str()), Tone::Dim});
  if (const std::string clock = get("clock_offset"); clock != "-") lines.push_back({row(srf_viz::tr("iphone-srf.common.clock_offset")) + clock + " s", Tone::Dim});
  return lines;
}

std::string value(const srf_engine::msgs::DiagnosticStatus& status, const char* key, const char* fallback) {
  return srf_viz::core::DeviceStatus::value(status, key, fallback);
}

std::string trouble(const std::optional<srf_engine::msgs::DiagnosticStatus>& status, const std::string& name, const std::string& node) {
  if (!status) return srf_viz::i18n::text("iphone-srf.common.sends_no_values_check_that", name.c_str(), node.c_str());
  const auto get = [&status](const char* key) { return srf_viz::core::DeviceStatus::value(*status, key); };
  if (get("connected") != "true") return srf_viz::i18n::text("iphone-srf.common.is_not_connected", name.c_str(), status->message.c_str());
  const std::string rate = get("imu_rate");
  if (rate == "off") return srf_viz::tr("iphone-srf.common.the_imu_is_off_turn");
  return rate == "-" || rate == "0.0" ? status->message : "";
}

}  // namespace iphone_srf::viz
