#include "aircraft_profiles/AircraftProfile.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>

namespace xpt::aircraft {
std::vector<std::filesystem::path> discoverAircraft(const std::filesystem::path& root) {
  std::vector<std::filesystem::path> result; std::error_code ec;
  if (!std::filesystem::is_directory(root, ec)) return result;
  for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
    if (ec) { ec.clear(); continue; }
    if (it->is_regular_file(ec) && it->path().extension() == ".acf") result.push_back(it->path());
  }
  std::sort(result.begin(), result.end()); return result;
}
std::string inferIcaoType(const std::filesystem::path& path) {
  const std::string text = path.string();
  const std::map<std::string, std::string> known = {
    {"A330", "A333"}, {"737-800", "B738"}, {"b738", "B738"}, {"MD-82", "MD82"}, {"MD80", "MD82"}, {"Citation", "C750"},
    {"CirrusSF50", "SF50"}, {"Vision", "SF50"}, {"Cessna_172", "C172"}, {"SR22", "SR22"}, {"Baron", "BE58"}, {"C90B", "C90B"},
    {"Lancair", "EVOP"}, {"RV-10", "RV10"}, {"PA-18", "PA18"}, {"F-14", "F14"}, {"F-4", "F4"}, {"R22", "R22"},
    {"S-76", "S76"}, {"ASK21", "ASK2"}, {"Aerolite", "ULAC"}, {"ALIA", "ALIA"}, {"L5_Sentinel", "L5"}
  };
  for (const auto& [needle, code] : known) if (text.find(needle) != std::string::npos) return code;
  return "ZZZZ";
}
AircraftProfile makeBaselineProfile(const std::filesystem::path& path) {
  AircraftProfile p; p.id = path.stem().string(); p.acfPath = path; p.icaoType = inferIcaoType(path);
  p.requiredDatarefs = {"sim/flightmodel/position/latitude", "sim/flightmodel/position/longitude", "sim/flightmodel/position/elevation"};
  p.optionalDatarefs = {"sim/cockpit2/controls/flap_ratio", "sim/cockpit2/controls/gear_handle_down", "sim/cockpit2/switches/beacon_on", "sim/cockpit2/switches/strobe_lights_on"};
  p.allowedCommands = {"sim/flight_controls/landing_gear_toggle", "sim/flight_controls/flaps_up", "sim/flight_controls/flaps_down", "sim/autopilot/servos_off_any"};
  return p;
}

bool isStockAirframe(std::string_view path) {
  constexpr std::string_view stock = "Aircraft/Laminar Research/";
  if (path.size() > 160 || !path.starts_with(stock) || !path.ends_with(".acf")) return false;
  if (std::any_of(path.begin(), path.end(), [](unsigned char c) {
        return c < 32 || c > 126 || c == '\\' || c == ':' || c == '"';
      })) return false;
  path.remove_prefix(stock.size());
  while (!path.empty()) {
    const auto slash = path.find('/');
    const auto component = path.substr(0, slash);
    if (component.empty() || component == "." || component == "..") return false;
    if (slash == std::string_view::npos) return true;
    path.remove_prefix(slash + 1);
  }
  return false;
}

std::optional<std::string> parkedFlightConfig(const std::filesystem::path& simRoot, std::string_view relativePath,
                                               const protocol::AircraftState& position) {
  const auto& velocity = position.linearVelocityMps;
  if (!isStockAirframe(relativePath) || !position.onGround || position.engineBits != 0 ||
      !(std::hypot(velocity[0], velocity[1], velocity[2]) <= 2.0F) || !(std::abs(position.latitudeDeg) <= 90.0) ||
      !(std::abs(position.longitudeDeg) <= 180.0) ||
      !(position.headingDeg >= 0.0F && position.headingDeg <= 360.0F)) return std::nullopt;

  std::error_code error;
  const auto root = std::filesystem::canonical(simRoot, error);
  if (error) return std::nullopt;
  const auto stock = root / "Aircraft" / "Laminar Research";
  const auto candidate = std::filesystem::canonical(root / relativePath, error);
  if (error || !std::filesystem::is_regular_file(candidate, error) || error) return std::nullopt;
  const auto inside = candidate.lexically_relative(stock);
  if (inside.empty() || inside.is_absolute() || *inside.begin() == ".." || candidate.extension() != ".acf")
    return std::nullopt;
  const auto installedPath = (std::filesystem::path("Aircraft/Laminar Research") / inside).generic_string();
  if (installedPath != relativePath) return std::nullopt;

  std::ostringstream json;
  json.imbue(std::locale::classic());
  json << std::setprecision(12) << "{\"aircraft\":{\"path\":" << std::quoted(installedPath)
       << "},\"lle_ground_start\":{\"latitude\":" << position.latitudeDeg
       << ",\"longitude\":" << position.longitudeDeg << ",\"heading_true\":" << position.headingDeg
       << "},\"engine_status\":{\"all_engines\":{\"running\":false}}}";
  return json.str();
}
}
