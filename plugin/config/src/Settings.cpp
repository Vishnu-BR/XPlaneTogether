#include "config/Settings.hpp"

#include <algorithm>
#include <fstream>
#include <random>
#include <string_view>

namespace xpt::config {
namespace {
bool printable(std::string_view text) {
  return std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c <= 126; });
}
}

Settings readSettings(const std::filesystem::path& path) {
  Settings settings;
  std::error_code error;
  const auto size = std::filesystem::file_size(path, error);
  if (error || size > 4096) return settings;
  std::ifstream in(path, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto split = line.find('=');
    if (split == std::string::npos) continue;
    const auto key = std::string_view(line).substr(0, split);
    const auto value = std::string_view(line).substr(split + 1);
    if (key == "pilot" && !value.empty() && value.size() <= protocol::kPilotNameLength && printable(value))
      settings.pilot.name = value;
    else if (key == "callsign" && !value.empty() && value.size() <= protocol::kCallsignLength &&
             value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == std::string_view::npos)
      settings.pilot.callsign = value;
    else if (key == "last_peer" && value.size() <= 48 && printable(value)) settings.rememberedPeer = value;
    else if (key == "rate" && (value == "15" || value == "20" || value == "30"))
      settings.updateHz = value == "15" ? 15 : value == "20" ? 20 : 30;
    else if (key == "interpolation_ms" && (value == "65" || value == "100" || value == "150"))
      settings.interpolationMs = value == "65" ? 65 : value == "100" ? 100 : 150;
    else if (key == "name_tags") settings.nameTags = value != "0";
    else if (key == "remember_peer") settings.rememberPeer = value == "1";
    else if (key == "debug") settings.debugLogging = value == "1";
    else if (key == "time_sync") settings.pilot.shareTime = value == "1";
    else if (key == "weather_sync") settings.pilot.shareWeather = value == "1";
  }
  if (!settings.rememberPeer) settings.rememberedPeer.clear();
  return settings;
}

bool saveSettings(const std::filesystem::path& path, const Settings& settings) {
  if (path.empty() || protocol::encodePilotIdentity(settings.pilot).empty() ||
      settings.rememberedPeer.size() > 48 || !printable(settings.rememberedPeer)) return false;
  auto temp = path;
  temp += ".tmp-" + std::to_string(std::random_device{}());
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << "pilot=" << settings.pilot.name << '\n'
        << "callsign=" << settings.pilot.callsign << '\n'
        << "last_peer=" << (settings.rememberPeer ? settings.rememberedPeer : "") << '\n'
        << "rate=" << settings.updateHz << '\n'
        << "interpolation_ms=" << settings.interpolationMs << '\n'
        << "name_tags=" << settings.nameTags << '\n'
        << "remember_peer=" << settings.rememberPeer << '\n'
        << "debug=" << settings.debugLogging << '\n'
        << "time_sync=" << settings.pilot.shareTime << '\n'
        << "weather_sync=" << settings.pilot.shareWeather << '\n';
    out.close();
    if (!out) {
      std::error_code ignored;
      std::filesystem::remove(temp, ignored);
      return false;
    }
  }
  std::error_code error;
  std::filesystem::rename(temp, path, error);
  if (!error) return true;
  std::filesystem::remove(temp, error);
  return false;
}
}
