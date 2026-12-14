#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace xpt::aircraft {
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
}
