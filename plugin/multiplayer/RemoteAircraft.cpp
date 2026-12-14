#include "multiplayer/RemoteAircraft.hpp"

#if XPT_HAS_XPMP2
namespace xpt::multiplayer {
RemoteAircraft::RemoteAircraft(const protocol::AircraftState& initial)
    : XPMP2::Aircraft(initial.icaoType.empty() ? "ZZZZ" : initial.icaoType, "", initial.livery,
                      0, "", "XPTPEER"), state_(initial) {
  label = "XPlaneTogether";
  UpdatePosition(0, 0);
}
void RemoteAircraft::UpdatePosition(float, int) {
  SetLocation(state_.latitudeDeg, state_.longitudeDeg, state_.altitudeMslM / 0.3048, state_.onGround);
  SetPitch(state_.pitchDeg);
  SetRoll(state_.rollDeg);
  SetHeading(state_.headingDeg);
  SetGearRatio(state_.gearRatio);
  SetFlapRatio(state_.flapRatio);
  SetSpoilerRatio(state_.spoilerRatio);
  SetLightsBeacon((state_.lightBits & 1u) != 0);
  SetLightsStrobe((state_.lightBits & 2u) != 0);
  SetLightsLanding((state_.lightBits & 4u) != 0);
  SetLightsTaxi((state_.lightBits & 8u) != 0);
  SetLightsNav((state_.lightBits & 16u) != 0);
  SetThrustRatio(state_.engineBits ? state_.throttleRatio : 0.0F);
}
}
#endif
