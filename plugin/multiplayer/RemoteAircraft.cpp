#include "multiplayer/RemoteAircraft.hpp"

#if XPT_HAS_XPMP2
namespace xpt::multiplayer {
RemoteAircraft::RemoteAircraft(const std::string& icaoType, const std::string& livery, const std::string& callsign)
    : XPMP2::Aircraft(icaoType, "", livery, 0, "", callsign) { label = callsign; }
void RemoteAircraft::UpdatePosition(float, int) {
  SetLocation(state_.latitudeDeg, state_.longitudeDeg, state_.altitudeMslM * 3.280839895F, state_.onGround);
  SetPitch(state_.pitchDeg); SetRoll(state_.rollDeg); SetHeading(state_.headingDeg); SetGearRatio(state_.gearRatio); SetFlapRatio(state_.flapRatio); SetSpoilerRatio(state_.spoilerRatio);
  SetLightsBeacon((state_.lightBits & 1u) != 0); SetLightsStrobe((state_.lightBits & 2u) != 0); SetLightsLanding((state_.lightBits & 4u) != 0); SetLightsTaxi((state_.lightBits & 8u) != 0);
  SetEngineRotRpm(state_.engineBits ? 1200.0F : 0.0F);
}
}
#endif
