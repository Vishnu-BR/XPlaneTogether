#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>

namespace xpt::protocol {
inline constexpr std::size_t kPilotNameLength = 32;
inline constexpr std::size_t kCallsignLength = 12;
struct PilotIdentity {
  std::string name{"Pilot"};
  std::string callsign{"XPT"};
  std::uint32_t simulatorVersion{};
  bool shareTime{};
  bool shareWeather{};
  bool nativeFlightPlans{};
  bool operator==(const PilotIdentity&) const = default;
};

[[nodiscard]] std::vector<std::byte> encodePilotIdentity(const PilotIdentity& identity);
[[nodiscard]] std::optional<PilotIdentity> decodePilotIdentity(std::span<const std::byte> payload);
}
