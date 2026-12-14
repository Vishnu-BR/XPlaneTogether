#pragma once

#include "protocol/Types.hpp"

#if XPT_HAS_XPMP2
#include <XPMPAircraft.h>

namespace xpt::multiplayer {
class RemoteAircraft final : public XPMP2::Aircraft {
 public:
  explicit RemoteAircraft(const protocol::AircraftState& initial);
  void setState(const protocol::AircraftState& state) { state_ = state; }
  void UpdatePosition(float elapsedSinceLastCall, int flightLoopCounter) override;
 private:
  protocol::AircraftState state_;
  std::array<float, 4> engineAngle_{};
  float wheelAngle_{}, propAngle_{};
  bool previousGround_{};
};
}
#endif
