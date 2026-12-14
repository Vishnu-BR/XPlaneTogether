#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>

namespace xpt::protocol {
struct SimClock {
  float seconds{};
  std::uint32_t day{};
};
struct WindLayer {
  float altitudeM{}, speedMps{-1}, directionDeg{}, gustMps{}, shearDeg{}, turbulence{};
};
struct CloudLayer {
  float type{}, coverage{}, baseM{}, topM{};
};
struct RegionalWeather {
  float latitude{}, longitude{}, elevationM{}, temperatureC{}, pressurePa{}, visibilityM{}, precipitation{};
  std::array<WindLayer, 5> wind{};
  std::array<CloudLayer, 3> clouds{};
  float ceilingFt{};
};
struct EnvironmentState {
  std::uint32_t cockpit{};
  std::optional<SimClock> clock;
  std::optional<RegionalWeather> weather;
};
[[nodiscard]] std::vector<std::byte> encodeEnvironment(const EnvironmentState& state);
[[nodiscard]] std::optional<EnvironmentState> decodeEnvironment(std::span<const std::byte> bytes);
}
