#pragma once

#include "protocol/Types.hpp"

#include <XPLMDataAccess.h>

#include <chrono>
#include <optional>

namespace xpt::xplane {
class LocalAircraft {
 public:
  LocalAircraft();
  void reload() { nextIdentity_ = {}; }
  std::optional<protocol::AircraftState> read(std::chrono::steady_clock::time_point now);

 private:
  XPLMDataRef latitude_, longitude_, altitude_;
  XPLMDataRef pitch_, roll_, heading_, groundSpeed_, track_, verticalSpeed_;
  XPLMDataRef ground_, icao_, liveryPath_, gear_, flaps_, spoilers_, throttles_, engines_;
  XPLMDataRef slats_, reversers_, wheelSteer_, wheelRotation_, tireDeflection_, propRotation_, engineRotation_;
  std::array<XPLMDataRef, 3> yoke_, angularRates_;
  std::array<XPLMDataRef, 5> lights_;
  std::chrono::steady_clock::time_point nextIdentity_{};
  std::string type_, livery_;
};
}
