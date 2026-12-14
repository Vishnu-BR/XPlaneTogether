#pragma once

#include "protocol/Types.hpp"

#if XPT_HAS_XPMP2
#include <XPMPAircraft.h>

namespace xpt::multiplayer {
class RemoteAircraft final : public XPMP2::Aircraft {
 public:
  RemoteAircraft(const std::string& icaoType, const std::string& livery, const std::string& callsign);
  void setState(const protocol::AircraftState& state) { state_ = state; }
  void UpdatePosition(float elapsedSinceLastCall, int flightLoopCounter) override;
 private:
  protocol::AircraftState state_;
};
}
#endif
