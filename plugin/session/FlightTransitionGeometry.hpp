#pragma once

#include "protocol/Types.hpp"

#include <optional>

namespace xpt::session {
enum class EntryMode { Parked, Airborne };

[[nodiscard]] bool isParked(const protocol::AircraftState& aircraft);
[[nodiscard]] bool canRendezvous(const protocol::AircraftState& local, const protocol::AircraftState& peer);
[[nodiscard]] bool canJoinFlight(EntryMode mode, const protocol::AircraftState& local,
                                 const protocol::AircraftState& peer);
[[nodiscard]] std::optional<protocol::AircraftState> formationDeparture(const protocol::AircraftState& host);
}
