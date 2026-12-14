#include "xplane/LocalAircraft.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>

namespace xpt::xplane {
namespace {
using namespace std::chrono_literals;

float scalar(XPLMDataRef ref) { return ref ? XPLMGetDataf(ref) : 0.0F; }
float ratio(XPLMDataRef ref) { return std::clamp(scalar(ref), 0.0F, 1.0F); }

std::string readString(XPLMDataRef ref) {
  if (!ref) return {};
  char text[1024]{};
  XPLMGetDatab(ref, text, 0, sizeof(text) - 1);
  return text;
}

std::string liveryName(std::string_view path) {
  const auto end = path.find_last_not_of("/\\:");
  if (end == std::string_view::npos) return {};
  path = path.substr(0, end + 1);
  const auto part = path.substr(path.find_last_of("/\\:") + 1, 64);
  std::string result(part);
  std::replace_if(result.begin(), result.end(), [](unsigned char c) { return c < 32 || c > 126; }, '_');
  return result;
}
}

LocalAircraft::LocalAircraft()
    : latitude_(XPLMFindDataRef("sim/flightmodel/position/latitude")),
      longitude_(XPLMFindDataRef("sim/flightmodel/position/longitude")),
      altitude_(XPLMFindDataRef("sim/flightmodel/position/elevation")),
      pitch_(XPLMFindDataRef("sim/flightmodel/position/theta")),
      roll_(XPLMFindDataRef("sim/flightmodel/position/phi")),
      heading_(XPLMFindDataRef("sim/flightmodel/position/psi")),
      groundSpeed_(XPLMFindDataRef("sim/flightmodel/position/groundspeed")),
      track_(XPLMFindDataRef("sim/flightmodel/position/hpath")),
      verticalSpeed_(XPLMFindDataRef("sim/flightmodel/position/local_vy")),
      ground_(XPLMFindDataRef("sim/flightmodel/failures/onground_any")),
      icao_(XPLMFindDataRef("sim/aircraft/view/acf_ICAO")),
      liveryPath_(XPLMFindDataRef("sim/aircraft/view/acf_livery_path")),
      gear_(XPLMFindDataRef("sim/flightmodel2/gear/deploy_ratio")),
      flaps_(XPLMFindDataRef("sim/flightmodel2/controls/flap1_deploy_ratio")),
      spoilers_(XPLMFindDataRef("sim/flightmodel2/controls/speedbrake_ratio")),
      throttles_(XPLMFindDataRef("sim/cockpit2/engine/actuators/throttle_ratio_all")),
      engines_(XPLMFindDataRef("sim/flightmodel2/engines/engine_is_burning_fuel")),
      lights_{
          XPLMFindDataRef("sim/cockpit2/switches/beacon_on"),
          XPLMFindDataRef("sim/cockpit2/switches/strobe_lights_on"),
          XPLMFindDataRef("sim/cockpit2/switches/landing_lights_on"),
          XPLMFindDataRef("sim/cockpit2/switches/taxi_light_on"),
          XPLMFindDataRef("sim/cockpit2/switches/navigation_lights_on"),
      } {}

std::optional<protocol::AircraftState> LocalAircraft::read(std::chrono::steady_clock::time_point now) {
  if (!latitude_ || !longitude_ || !altitude_ || !pitch_ || !roll_ || !heading_) return std::nullopt;
  if (now >= nextIdentity_) {
    nextIdentity_ = now + 2s;
    type_ = readString(icao_);
    if (type_.size() > 4 || type_.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos)
      type_ = "ZZZZ";
    livery_ = liveryName(readString(liveryPath_));
  }
  if (type_.empty()) return std::nullopt;

  protocol::AircraftState result;
  result.latitudeDeg = XPLMGetDatad(latitude_);
  result.longitudeDeg = XPLMGetDatad(longitude_);
  result.altitudeMslM = XPLMGetDatad(altitude_);
  result.pitchDeg = scalar(pitch_);
  result.rollDeg = scalar(roll_);
  result.headingDeg = scalar(heading_);
  const float track = scalar(track_) * std::numbers::pi_v<float> / 180.0F;
  const float speed = scalar(groundSpeed_);
  result.linearVelocityMps = {speed * std::sin(track), scalar(verticalSpeed_), speed * std::cos(track)};
  if (gear_) {
    std::array<float, 10> gear{};
    XPLMGetDatavf(gear_, gear.data(), 0, static_cast<int>(gear.size()));
    result.gearRatio = std::clamp(*std::max_element(gear.begin(), gear.end()), 0.0F, 1.0F);
  }
  result.flapRatio = ratio(flaps_);
  result.spoilerRatio = ratio(spoilers_);
  result.throttleRatio = ratio(throttles_);
  result.onGround = ground_ && XPLMGetDatai(ground_) != 0;
  for (std::size_t i = 0; i < lights_.size(); ++i) {
    if (lights_[i] && XPLMGetDatai(lights_[i])) result.lightBits |= (1u << i);
  }
  if (engines_) {
    std::array<int, 16> running{};
    XPLMGetDatavi(engines_, running.data(), 0, static_cast<int>(running.size()));
    for (std::size_t i = 0; i < running.size(); ++i) {
      if (running[i] != 0) result.engineBits |= (1u << i);
    }
  }
  result.icaoType = type_;
  result.livery = livery_;
  return result;
}
}
