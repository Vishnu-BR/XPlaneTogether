#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>
#include <vector>

namespace xpt::protocol {
std::vector<std::byte> encodeAircraftState(const AircraftState& state);
std::optional<AircraftState> decodeAircraftState(std::span<const std::byte> bytes);
std::vector<std::byte> encodeFlightControls(const FlightControls& controls);
std::optional<FlightControls> decodeFlightControls(std::span<const std::byte> bytes);
bool validCommand(CockpitCommand command) noexcept;
}
