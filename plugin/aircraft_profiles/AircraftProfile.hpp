#pragma once

#include "protocol/Types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace xpt::aircraft {
inline constexpr std::string_view kStockC172SpAirframe =
    "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf";
inline constexpr std::string_view kStockB738Airframe = "Aircraft/Laminar Research/Boeing 737-800/b738.acf";
inline constexpr std::string_view kStockSf50Airframe = "Aircraft/Laminar Research/Cirrus Vision SF50/CirrusSF50.acf";

struct AircraftProfile {
  std::string id;
  std::filesystem::path acfPath;
  std::string icaoType;
  std::vector<std::string> requiredDatarefs;
  std::vector<std::string> optionalDatarefs;
  std::vector<std::string> allowedCommands;
  std::string validationStatus{"NOT STARTED"};
};
std::vector<std::filesystem::path> discoverAircraft(const std::filesystem::path& aircraftRoot);
std::string inferIcaoType(const std::filesystem::path& acfPath);
AircraftProfile makeBaselineProfile(const std::filesystem::path& acfPath);
bool isStockAirframe(std::string_view relativePath);
std::optional<std::string> parkedFlightConfig(const std::filesystem::path& simRoot, std::string_view relativePath,
                                               const protocol::AircraftState& position);
}
