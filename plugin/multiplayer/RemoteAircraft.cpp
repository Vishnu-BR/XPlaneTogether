#include "multiplayer/RemoteAircraft.hpp"

#if XPT_HAS_XPMP2
#include <algorithm>
#include <cmath>
#include <numbers>

namespace xpt::multiplayer {
RemoteAircraft::RemoteAircraft(const protocol::AircraftState& initial)
    : XPMP2::Aircraft(initial.icaoType.empty() ? "ZZZZ" : initial.icaoType, "", initial.livery,
                      0, "", "XPTPEER"), state_(initial), previousGround_(initial.onGround) {
  label = "XPlaneTogether";
  UpdatePosition(0, 0);
}
void RemoteAircraft::UpdatePosition(float elapsed, int) {
  SetLocation(state_.latitudeDeg, state_.longitudeDeg, state_.altitudeMslM / 0.3048, state_.onGround);
  SetPitch(state_.pitchDeg);
  SetRoll(state_.rollDeg);
  SetHeading(state_.headingDeg);
  SetGearRatio(state_.gearRatio);
  SetFlapRatio(state_.flapRatio);
  SetSpoilerRatio(state_.spoilerRatio);
  SetSpeedbrakeRatio(state_.spoilerRatio);
  SetLightsBeacon((state_.lightBits & 1u) != 0);
  SetLightsStrobe((state_.lightBits & 2u) != 0);
  SetLightsLanding((state_.lightBits & 4u) != 0);
  SetLightsTaxi((state_.lightBits & 8u) != 0);
  SetLightsNav((state_.lightBits & 16u) != 0);
  SetThrustRatio(state_.engineBits ? state_.throttleRatio : 0.0F);
  SetTouchDown(state_.onGround && !previousGround_);
  previousGround_ = state_.onGround;
  const auto a = state_.animation.value_or(protocol::AircraftAnimation{});
  SetSlatRatio(a.slats);
  SetNoseWheelAngle(a.noseWheelDeg);
  SetNoseGearDeflection(a.noseDeflectionM);
  SetTireDeflection(a.mainDeflectionM);
  SetReversDeployRatio(a.reversers);
  SetThrustReversRatio(a.reversers);
  SetYokePitchRatio(a.yoke[0]);
  SetYokeRollRatio(a.yoke[1]);
  SetYokeHeadingRatio(a.yoke[2]);
  const float seconds = std::clamp(elapsed, 0.0F, 0.25F);
  const auto rotate = [seconds](float angle, float rate) {
    const auto degrees = std::fmod(angle + rate * seconds * (180.0F / std::numbers::pi_v<float>), 360.0F);
    return degrees < 0 ? degrees + 360.0F : degrees;
  };
  wheelAngle_ = rotate(wheelAngle_, a.wheelRadPerSec);
  propAngle_ = rotate(propAngle_, a.propRadPerSec);
  SetTireRotAngle(wheelAngle_);
  SetTireRotRad(a.wheelRadPerSec);
  SetPropRotAngle(propAngle_);
  SetPropRotRad(a.propRadPerSec);
  SetEngineRotRad(a.engineRadPerSec.front());
  for (std::size_t i = 0; i < engineAngle_.size(); ++i) {
    engineAngle_[i] = rotate(engineAngle_[i], a.engineRadPerSec[i]);
    if (i == 0) SetEngineRotAngle(engineAngle_[i]);
    SetEngineRotAngle(i + 1, engineAngle_[i]);
    SetEngineRotRad(i + 1, a.engineRadPerSec[i]);
  }
}
}
#endif
