#include "shared_cockpit/SimulatorCockpit.hpp"

#include <XPLMNavigation.h>
#include <XPLMScenery.h>

#include "aircraft_profiles/AircraftProfile.hpp"

#include <XPLMGraphics.h>
#include <XPLMPlanes.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace xpt::shared_cockpit {
namespace {
using Command = protocol::CockpitCommand;

constexpr std::pair<Command, const char*> kCommands[] = {
    {Command::GearToggle, "sim/flight_controls/landing_gear_toggle"},
    {Command::FlapsUp, "sim/flight_controls/flaps_up"},
    {Command::FlapsDown, "sim/flight_controls/flaps_down"},
    {Command::SpeedbrakeToggle, "sim/flight_controls/speed_brakes_toggle"},
    {Command::ParkingBrakeToggle, "sim/flight_controls/brakes_toggle_max"},
    {Command::AutopilotDisconnect, "sim/autopilot/servos_off_any"},
    {Command::HeadingSync, "sim/autopilot/heading_sync_pilot"},
    {Command::AltitudeSync, "sim/autopilot/altitude_sync"},
    {Command::BatteryToggle, "sim/electrical/battery_1_toggle"},
    {Command::Battery1On, "sim/electrical/battery_1_on"},
    {Command::Battery1Off, "sim/electrical/battery_1_off"},
    {Command::AvionicsOn, "sim/systems/avionics_on"},
    {Command::AvionicsOff, "sim/systems/avionics_off"},
    {Command::BeaconToggle, "sim/lights/beacon_lights_toggle"},
    {Command::StrobeToggle, "sim/lights/strobe_lights_toggle"},
    {Command::LandingLightsToggle, "sim/lights/landing_lights_toggle"},
    {Command::TaxiLightsToggle, "sim/lights/taxi_lights_toggle"},
    {Command::GeneratorToggle, "sim/electrical/generator_1_toggle"},
    {Command::PitotHeatToggle, "sim/ice/pitot_heat0_tog"},
    {Command::Com1Swap, "sim/radios/com1_standy_flip"},
    {Command::Com2Swap, "sim/radios/com2_standy_flip"},
    {Command::Nav1Swap, "sim/radios/nav1_standy_flip"},
    {Command::Nav2Swap, "sim/radios/nav2_standy_flip"},
    {Command::HeadingDown, "sim/autopilot/heading_down"},
    {Command::HeadingUp, "sim/autopilot/heading_up"},
    {Command::AltitudeDown, "sim/autopilot/altitude_down"},
    {Command::AltitudeUp, "sim/autopilot/altitude_up"},
    {Command::BarometerDown, "sim/instruments/barometer_down"},
    {Command::BarometerUp, "sim/instruments/barometer_up"},
    {Command::Com1CoarseDown833, "sim/radios/stby_com1_coarse_down_833"},
    {Command::Com1CoarseUp833, "sim/radios/stby_com1_coarse_up_833"},
    {Command::Com1FineDown833, "sim/radios/stby_com1_fine_down_833"},
    {Command::Com1FineUp833, "sim/radios/stby_com1_fine_up_833"},
    {Command::Com2CoarseDown833, "sim/radios/stby_com2_coarse_down_833"},
    {Command::Com2CoarseUp833, "sim/radios/stby_com2_coarse_up_833"},
    {Command::Com2FineDown833, "sim/radios/stby_com2_fine_down_833"},
    {Command::Com2FineUp833, "sim/radios/stby_com2_fine_up_833"},
    {Command::Com1CoarseDown, "sim/radios/stby_com1_coarse_down"},
    {Command::Com1CoarseUp, "sim/radios/stby_com1_coarse_up"},
    {Command::Com1FineDown, "sim/radios/stby_com1_fine_down"},
    {Command::Com1FineUp, "sim/radios/stby_com1_fine_up"},
    {Command::Com2CoarseDown, "sim/radios/stby_com2_coarse_down"},
    {Command::Com2CoarseUp, "sim/radios/stby_com2_coarse_up"},
    {Command::Com2FineDown, "sim/radios/stby_com2_fine_down"},
    {Command::Com2FineUp, "sim/radios/stby_com2_fine_up"},
    {Command::Nav1CoarseDown, "sim/radios/stby_nav1_coarse_down"},
    {Command::Nav1CoarseUp, "sim/radios/stby_nav1_coarse_up"},
    {Command::Nav1FineDown, "sim/radios/stby_nav1_fine_down"},
    {Command::Nav1FineUp, "sim/radios/stby_nav1_fine_up"},
    {Command::Nav2CoarseDown, "sim/radios/stby_nav2_coarse_down"},
    {Command::Nav2CoarseUp, "sim/radios/stby_nav2_coarse_up"},
    {Command::Nav2FineDown, "sim/radios/stby_nav2_fine_down"},
    {Command::Nav2FineUp, "sim/radios/stby_nav2_fine_up"},
    {Command::TransponderOff, "sim/transponder/transponder_off"},
    {Command::TransponderStandby, "sim/transponder/transponder_standby"},
    {Command::TransponderOn, "sim/transponder/transponder_on"},
    {Command::TransponderAltitude, "sim/transponder/transponder_alt"},
    {Command::TransponderTest, "sim/transponder/transponder_test"},
    {Command::TransponderIdent, "sim/transponder/transponder_ident"},
    {Command::TransponderClear, "sim/transponder/transponder_CLR"},
    {Command::TransponderDigit0, "sim/transponder/transponder_digit_0"},
    {Command::TransponderDigit1, "sim/transponder/transponder_digit_1"},
    {Command::TransponderDigit2, "sim/transponder/transponder_digit_2"},
    {Command::TransponderDigit3, "sim/transponder/transponder_digit_3"},
    {Command::TransponderDigit4, "sim/transponder/transponder_digit_4"},
    {Command::TransponderDigit5, "sim/transponder/transponder_digit_5"},
    {Command::TransponderDigit6, "sim/transponder/transponder_digit_6"},
    {Command::TransponderDigit7, "sim/transponder/transponder_digit_7"},
};

constexpr std::pair<Command, const char*> kGnsSwapCommands[] = {
    {Command::Com1Swap, "sim/GPS/g430n1_com_ff"},
    {Command::Com2Swap, "sim/GPS/g430n2_com_ff"},
    {Command::Nav1Swap, "sim/GPS/g430n1_nav_ff"},
    {Command::Nav2Swap, "sim/GPS/g430n2_nav_ff"},
};

struct GnsKnob {
  const char* name;
  int radioIndex;
  Command com;
  Command nav;
};

constexpr GnsKnob kGnsKnobs[] = {
    {"sim/GPS/g430n1_coarse_down", 0, Command::Com1CoarseDown833, Command::Nav1CoarseDown},
    {"sim/GPS/g430n1_coarse_up",   0, Command::Com1CoarseUp833,   Command::Nav1CoarseUp},
    {"sim/GPS/g430n1_fine_down",   0, Command::Com1FineDown833,   Command::Nav1FineDown},
    {"sim/GPS/g430n1_fine_up",     0, Command::Com1FineUp833,     Command::Nav1FineUp},
    {"sim/GPS/g430n2_coarse_down", 1, Command::Com2CoarseDown833, Command::Nav2CoarseDown},
    {"sim/GPS/g430n2_coarse_up",   1, Command::Com2CoarseUp833,   Command::Nav2CoarseUp},
    {"sim/GPS/g430n2_fine_down",   1, Command::Com2FineDown833,   Command::Nav2FineDown},
    {"sim/GPS/g430n2_fine_up",     1, Command::Com2FineUp833,     Command::Nav2FineUp},
};

template <std::size_t N>
std::array<XPLMDataRef, N> refs(const char* const (&names)[N]) {
  std::array<XPLMDataRef, N> result{};
  for (std::size_t i = 0; i < N; ++i) result[i] = XPLMFindDataRef(names[i]);
  return result;
}

float scalar(XPLMDataRef ref) {
  const float result = ref ? XPLMGetDataf(ref) : 0.0F;
  return std::isfinite(result) ? result : 0.0F;
}
int integer(XPLMDataRef ref) { return ref ? XPLMGetDatai(ref) : 0; }
int firstInt(XPLMDataRef ref) {
  int value{};
  if (ref) XPLMGetDatavi(ref, &value, 0, 1);
  return value;
}
float ratio(XPLMDataRef ref) { return std::clamp(scalar(ref), 0.0F, 1.0F); }
bool writable(XPLMDataRef ref) { return ref && XPLMCanWriteDataRef(ref) != 0; }
void set(XPLMDataRef ref, float value) { if (writable(ref)) XPLMSetDataf(ref, value); }
void set(XPLMDataRef ref, int value) { if (writable(ref)) XPLMSetDatai(ref, value); }
void setFirst(XPLMDataRef ref, int value) { if (writable(ref)) XPLMSetDatavi(ref, &value, 0, 1); }

std::array<float, 4> flightQuaternion(float roll, float pitch, float heading) {
  constexpr float factor = std::numbers::pi_v<float> / 360.0F;
  const float a = std::cos(heading * factor), b = std::cos(pitch * factor), c = std::cos(roll * factor);
  const float d = std::sin(heading * factor), e = std::sin(pitch * factor), f = std::sin(roll * factor);
  return {a*b*c + d*e*f, a*b*f - d*e*c, a*e*c + d*b*f, -a*e*f + d*b*c};
}
}

SimulatorCockpit::SimulatorCockpit()
    : airframe_(XPLMFindDataRef("sim/aircraft/view/acf_relative_path")),
      quaternion_(XPLMFindDataRef("sim/flightmodel/position/q")),
      indicated_(XPLMFindDataRef("sim/flightmodel/position/indicated_airspeed")),
      trueAir_(XPLMFindDataRef("sim/flightmodel/position/true_airspeed")),
      vs_(XPLMFindDataRef("sim/flightmodel/position/vh_ind_fpm")),
      agl_(XPLMFindDataRef("sim/flightmodel/position/y_agl")),
      flap_(XPLMFindDataRef("sim/cockpit2/controls/flap_handle_request_ratio")),
      parking_(XPLMFindDataRef("sim/flightmodel/controls/parkbrake")),
      gear_(XPLMFindDataRef("sim/cockpit2/controls/gear_handle_down")),
      avionics_(XPLMFindDataRef("sim/cockpit2/switches/avionics_power_on")),
      battery_(XPLMFindDataRef("sim/cockpit2/electrical/battery_on")),
      thrust_(XPLMFindDataRef("sim/flightmodel/engine/ENGN_thro_use")),
      throttle_(XPLMFindDataRef("sim/cockpit2/engine/actuators/throttle_ratio")),
      mixture_(XPLMFindDataRef("sim/cockpit2/engine/actuators/mixture_ratio")),
      prop_(XPLMFindDataRef("sim/cockpit2/engine/actuators/prop_rotation_speed_rad_sec")),
      engines_(XPLMFindDataRef("sim/aircraft/engine/acf_num_engines")),
      headingBug_(XPLMFindDataRef("sim/cockpit2/autopilot/heading_dial_deg_mag_pilot")),
      altitudeTarget_(XPLMFindDataRef("sim/cockpit2/autopilot/altitude_dial_ft")),
      verticalSpeedTarget_(XPLMFindDataRef("sim/cockpit2/autopilot/vvi_dial_fpm")),
      barometer_(XPLMFindDataRef("sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot")),
      speedbrake_(XPLMFindDataRef("sim/cockpit2/controls/speedbrake_ratio")),
      generator_(XPLMFindDataRef("sim/cockpit2/electrical/generator_on")),
      pitotHeat_(XPLMFindDataRef("sim/cockpit2/ice/ice_pitot_heat_on_pilot")),
      fuelSelector_(XPLMFindDataRef("sim/cockpit2/fuel/fuel_tank_selector")),
      transponderMode_(XPLMFindDataRef("sim/cockpit2/radios/actuators/transponder_mode")),
      gnsRadioFocus_(XPLMFindDataRef("sim/cockpit/g430/g430_nav_com_sel")),
      position_(refs({"sim/flightmodel/position/local_x", "sim/flightmodel/position/local_y", "sim/flightmodel/position/local_z"})),
      attitude_(refs({"sim/flightmodel/position/theta", "sim/flightmodel/position/phi", "sim/flightmodel/position/psi"})),
      velocity_(refs({"sim/flightmodel/position/local_vx", "sim/flightmodel/position/local_vy", "sim/flightmodel/position/local_vz"})),
      yoke_(refs({"sim/joystick/yoke_pitch_ratio", "sim/joystick/yoke_roll_ratio", "sim/joystick/yoke_heading_ratio"})),
      trim_(refs({"sim/cockpit2/controls/elevator_trim", "sim/cockpit2/controls/aileron_trim", "sim/cockpit2/controls/rudder_trim"})),
      brakes_(refs({"sim/cockpit2/controls/left_brake_ratio", "sim/cockpit2/controls/right_brake_ratio"})),
      lights_(refs({"sim/cockpit2/switches/beacon_on", "sim/cockpit2/switches/strobe_lights_on",
                    "sim/cockpit2/switches/landing_lights_on", "sim/cockpit2/switches/taxi_light_on",
                    "sim/cockpit2/switches/navigation_lights_on"})),
      radios_(refs({"sim/cockpit2/radios/actuators/com1_frequency_hz_833", "sim/cockpit2/radios/actuators/com2_frequency_hz_833",
                    "sim/cockpit2/radios/actuators/nav1_frequency_hz", "sim/cockpit2/radios/actuators/nav2_frequency_hz",
                    "sim/cockpit2/radios/actuators/transponder_code"})),
      standbyRadios_(refs({"sim/cockpit2/radios/actuators/com1_standby_frequency_hz_833",
                          "sim/cockpit2/radios/actuators/com2_standby_frequency_hz_833",
                          "sim/cockpit2/radios/actuators/nav1_standby_frequency_hz",
                          "sim/cockpit2/radios/actuators/nav2_standby_frequency_hz"})) {
  const auto addCommand = [this](const char* name, Command id, std::optional<Command> navId = {}, int radio = 0) {
    const auto ref = XPLMFindCommand(name);
    if (ref && std::none_of(commands_.begin(), commands_.end(), [ref](const auto& binding) { return binding.ref == ref; }))
      commands_.push_back({id, ref, navId, radio});
  };
  for (const auto& [id, name] : kCommands) addCommand(name, id);
  for (const auto& [id, name] : kGnsSwapCommands) addCommand(name, id);
  if (gnsRadioFocus_) {
    for (const auto& knob : kGnsKnobs) addCommand(knob.name, knob.com, knob.nav, knob.radioIndex);
  }
}

std::string SimulatorCockpit::airframe() const {
  if (!airframe_) return {};
  char value[512]{};
  XPLMGetDatab(airframe_, value, 0, sizeof(value) - 1);
  std::string path(value);
  std::replace(path.begin(), path.end(), '\\', '/');
  return aircraft::isStockAirframe(path) ? path : std::string{};
}

bool SimulatorCockpit::loadB738Profile() {
  if (airframe() != aircraft::kStockB738Airframe) return false;
  b738_.emplace();
  if (b738_->ready()) return true;
  b738_.reset();
  return false;
}

void SimulatorCockpit::unloadB738Profile() {
  b738_.reset();
  b738Mirrored_ = false;
  b738LeversMirrored_ = false;
  b738OverheadMirrored_ = false;
}

bool SimulatorCockpit::loadSf50Profile() {
  if (airframe() != aircraft::kStockSf50Airframe) return false;
  sf50_.emplace();
  if (sf50_->ready()) return true;
  sf50_.reset();
  return false;
}

void SimulatorCockpit::unloadSf50Profile() {
  sf50_.reset();
  sf50Mirrored_ = false;
}

bool SimulatorCockpit::loadExpandedProfile() {
  expanded_.emplace(airframe());
  if (expanded_->ready()) return true;
  expanded_.reset();
  return false;
}

void SimulatorCockpit::unloadExpandedProfile() {
  expanded_.reset();
  expandedMirrored_ = false;
}

std::optional<std::string> SimulatorCockpit::groundFlightConfig(std::string_view airframe,
                                                                const protocol::AircraftState& position) const {
  if (!XPLMFindSymbol("XPLMInitFlight")) return std::nullopt;
  char root[512]{};
  XPLMGetSystemPath(root);
  return aircraft::parkedFlightConfig(root, airframe, position);
}

bool SimulatorCockpit::startGroundFlight(const std::string& config) const {
  using InitFlight = XPLMInitResult(*)(const char*);
  const auto start = reinterpret_cast<InitFlight>(XPLMFindSymbol("XPLMInitFlight"));
  return start && start(config.c_str()) == xplm_Init_Success;
}

bool SimulatorCockpit::airborneClearance() const {
  return agl_ && XPLMGetDataf(agl_) >= 305.0F;
}

bool SimulatorCockpit::terrainClear(const protocol::AircraftState& pose) const {
  const auto probe = XPLMCreateProbe(xplm_ProbeY);
  if (!probe) return false;
  double x{}, y{}, z{};
  XPLMWorldToLocal(pose.latitudeDeg, pose.longitudeDeg, pose.altitudeMslM, &x, &y, &z);
  XPLMProbeInfo_t info{};
  info.structSize = sizeof(info);
  const auto result = XPLMProbeTerrainXYZ(probe, static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), &info);
  XPLMDestroyProbe(probe);
  return result == xplm_ProbeHitTerrain && y - info.locationY >= 305.0;
}

std::optional<std::string> SimulatorCockpit::nearestAirport(const protocol::AircraftState& pose) const {
  float latitude = static_cast<float>(pose.latitudeDeg);
  float longitude = static_cast<float>(pose.longitudeDeg);
  const auto nav = XPLMFindNavAid(nullptr, nullptr, &latitude, &longitude, nullptr, xplm_Nav_Airport);
  if (nav == XPLM_NAV_NOT_FOUND) return std::nullopt;
  char id[256]{};
  XPLMGetNavAidInfo(nav, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, id, nullptr, nullptr);
  const std::string airport(id);
  if (airport.empty() || airport.size() > 12 || airport.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos)
    return std::nullopt;
  return airport;
}

void SimulatorCockpit::startAtAirport(const std::string& airport) const {
  XPLMPlaceUserAtAirport(airport.c_str());
}

bool SimulatorCockpit::placeInFormation(const protocol::AircraftState& pose, const protocol::AircraftState& original) {
  if (physics_.active() || !canMirror() ||
      !physics_.setArrayItem("sim/operation/override/override_planepath", 0, 1)) return false;
  applyPose(pose);
  const bool placed = poseApplied(pose);
  if (!placed) applyPose(original);
  physics_.restore();
  return placed;
}

bool SimulatorCockpit::canMirror() const {
  return writable(quaternion_) && std::all_of(position_.begin(), position_.end(), writable) &&
         std::all_of(attitude_.begin(), attitude_.end(), writable) &&
         std::all_of(velocity_.begin(), velocity_.end(), writable);
}

protocol::CockpitSnapshot SimulatorCockpit::capture(const protocol::AircraftState& pose) const {
  protocol::CockpitSnapshot snapshot;
  snapshot.pose = pose;
  snapshot.indicatedAirspeed = std::clamp(scalar(indicated_), 0.0F, 2000.0F);
  snapshot.trueAirspeed = std::clamp(scalar(trueAir_), 0.0F, 1500.0F);
  snapshot.verticalSpeedFpm = std::clamp(scalar(vs_), -100000.0F, 100000.0F);
  snapshot.parkingBrake = ratio(parking_);
  snapshot.flapHandle = ratio(flap_);
  if (mixture_) XPLMGetDatavf(mixture_, &snapshot.mixture, 0, 1);
  snapshot.mixture = std::clamp(std::isfinite(snapshot.mixture) ? snapshot.mixture : 0.0F, 0.0F, 1.0F);
  snapshot.switches = (integer(avionics_) ? 1u : 0u) | (firstInt(battery_) ? 2u : 0u) | (integer(gear_) ? 4u : 0u);
  for (std::size_t i = 0; i < radios_.size(); ++i)
    snapshot.radios[i] = static_cast<std::uint32_t>(std::max(0, integer(radios_[i])));
  return snapshot;
}

protocol::CockpitSystems SimulatorCockpit::captureSystems() const {
  protocol::CockpitSystems systems;
  for (std::size_t i = 0; i < standbyRadios_.size(); ++i)
    systems.standbyRadios[i] = static_cast<std::uint32_t>(std::max(0, integer(standbyRadios_[i])));
  systems.headingBugDeg = std::clamp(scalar(headingBug_), 0.0F, 360.0F);
  systems.altitudeTargetFt = std::clamp(scalar(altitudeTarget_), -2000.0F, 100000.0F);
  systems.verticalSpeedTargetFpm = std::clamp(scalar(verticalSpeedTarget_), -20000.0F, 20000.0F);
  systems.barometerInHg = barometer_ ? std::clamp(scalar(barometer_), 20.0F, 35.0F) : 29.92F;
  systems.speedbrakeHandle = std::clamp(scalar(speedbrake_), -0.5F, 1.0F);
  systems.switches = (firstInt(generator_) ? 1u : 0u) | (integer(pitotHeat_) ? 2u : 0u);
  systems.fuelSelector = static_cast<std::uint32_t>(std::clamp(integer(fuelSelector_), 0, 5));
  systems.transponderMode = static_cast<std::uint32_t>(std::clamp(integer(transponderMode_), 0, 7));
  return systems;
}

std::optional<protocol::CockpitRoute> SimulatorCockpit::captureRoute(bool secondary) const {
  using PlanQuery = int(*)(int);
  using Entry = void(*)(int, int, XPLMNavType*, char*, XPLMNavRef*, int*, float*, float*);
  static const auto countEntries = reinterpret_cast<PlanQuery>(XPLMFindSymbol("XPLMCountFMSFlightPlanEntries"));
  static const auto activeEntry = reinterpret_cast<PlanQuery>(XPLMFindSymbol("XPLMGetDestinationFMSFlightPlanEntry"));
  static const auto entryInfo = reinterpret_cast<Entry>(XPLMFindSymbol("XPLMGetFMSFlightPlanEntryInfo"));
  if (secondary && (!countEntries || !activeEntry || !entryInfo)) return std::nullopt;
  constexpr int secondaryPlan = 1;  // SDK xplm_Fpl_CoPilot_Primary.
  const int entries = secondary ? countEntries(secondaryPlan) : XPLMCountFMSEntries();
  protocol::CockpitRoute route;
  const int count = std::clamp(entries, 0, static_cast<int>(protocol::kCockpitMaxPlanLegs));
  const int destination = secondary ? activeEntry(secondaryPlan) : XPLMGetDestinationFMSEntry();
  route.total = static_cast<std::uint8_t>(count);
  if (destination >= 0 && destination < count) route.active = static_cast<std::uint8_t>(destination);
  const int capacity = static_cast<int>(protocol::kCockpitRouteLegs);
  const int first = std::clamp(route.active == protocol::kNoActiveRouteLeg ? 0 : route.active - 8,
                               0, std::max(0, count - capacity));
  route.first = static_cast<std::uint8_t>(first);
  for (int i = first; i < std::min(first + capacity, count); ++i) {
    protocol::CockpitRouteLeg leg;
    std::array<char, 256> ident{};
    if (secondary) entryInfo(secondaryPlan, i, nullptr, ident.data(), nullptr, &leg.feet, nullptr, nullptr);
    else XPLMGetFMSEntryInfo(i, nullptr, ident.data(), nullptr, &leg.feet, nullptr, nullptr);
    for (std::size_t cell = 0; cell < leg.ident.size() && ident[cell] != '\0'; ++cell) leg.ident[cell] = ident[cell];
    route.legs.push_back(leg);
  }
  return route;
}

SimulatorCockpit::SavedFlight SimulatorCockpit::saveFlight(const protocol::AircraftState& pose) const {
  return {capture(pose), captureSystems(), b738_ ? b738_->capture() : std::nullopt,
          b738_ ? b738_->levers() : std::nullopt, b738_ ? std::optional{b738_->avionics().overhead()} : std::nullopt,
          sf50_ ? std::optional{sf50_->systems()} : std::nullopt,
          expanded_ ? std::optional{expanded_->capture()} : std::nullopt};
}

void SimulatorCockpit::mirrorNativePlan(std::size_t unit, const protocol::NativeFlightPlan& plan) {
  if (physics_.active() && saved_) navigation_.apply(unit, plan);
}

void SimulatorCockpit::restoreSettings(const SavedFlight& saved) {
  applyInstruments(saved.snapshot, false, true);
  applySystems(saved.systems, true);
  if (b738_ && saved.b738Panel) b738_->apply(*saved.b738Panel);
  if (b738_ && saved.b738Levers) b738_->mirrorLevers(*saved.b738Levers, protocol::kB738AllLevers);
  if (b738_ && saved.b738Overhead) b738_->avionics().mirror(*saved.b738Overhead);
  if (sf50_ && saved.sf50Systems) sf50_->mirror(*saved.sf50Systems);
  if (expanded_ && saved.panel) expanded_->mirror(*saved.panel, {}, true);
}

protocol::FlightControls SimulatorCockpit::controls() const {
  protocol::FlightControls controls;
  controls.pitch = std::clamp(scalar(yoke_[0]), -1.0F, 1.0F);
  controls.roll = std::clamp(scalar(yoke_[1]), -1.0F, 1.0F);
  controls.yaw = std::clamp(scalar(yoke_[2]), -1.0F, 1.0F);
  controls.leftBrake = ratio(brakes_[0]);
  controls.rightBrake = ratio(brakes_[1]);
  controls.pitchTrim = std::clamp(scalar(trim_[0]), -1.0F, 1.0F);
  controls.rollTrim = std::clamp(scalar(trim_[1]), -1.0F, 1.0F);
  controls.yawTrim = std::clamp(scalar(trim_[2]), -1.0F, 1.0F);
  const auto readControls = [](XPLMDataRef ref, auto& values, float scale) {
    if (ref) XPLMGetDatavf(ref, values.data(), 0, static_cast<int>(values.size()));
    for (auto& value : values) value = std::clamp(std::isfinite(value) ? value / scale : 0.0F, 0.0F, 1.0F);
  };
  readControls(throttle_, controls.throttles, 1.0F);
  readControls(mixture_, controls.mixtures, 1.0F);
  readControls(prop_, controls.propellers, 500.0F);
  return controls;
}

bool SimulatorCockpit::beginGuest(const protocol::AircraftState& pose) {
  if (saved_ || !canMirror()) return false;
  saved_ = saveFlight(pose);
  if (physics_.setArrayItem("sim/operation/override/override_planepath", 0, 1)) return true;
  saved_.reset();
  return false;
}

void SimulatorCockpit::applyPose(const protocol::AircraftState& pose) {
  double x{}, y{}, z{};
  XPLMWorldToLocal(pose.latitudeDeg, pose.longitudeDeg, pose.altitudeMslM, &x, &y, &z);
  XPLMSetDatad(position_[0], x);
  XPLMSetDatad(position_[1], y);
  XPLMSetDatad(position_[2], z);
  set(attitude_[0], pose.pitchDeg);
  set(attitude_[1], pose.rollDeg);
  set(attitude_[2], pose.headingDeg);
  auto q = flightQuaternion(pose.rollDeg, pose.pitchDeg, pose.headingDeg);
  XPLMSetDatavf(quaternion_, q.data(), 0, static_cast<int>(q.size()));
  for (std::size_t i = 0; i < velocity_.size(); ++i)
    set(velocity_[i], i == 2 ? -pose.linearVelocityMps[i] : pose.linearVelocityMps[i]);
}

bool SimulatorCockpit::poseApplied(const protocol::AircraftState& pose) const {
  if (!physics_.active()) return false;
  double x{}, y{}, z{};
  XPLMWorldToLocal(pose.latitudeDeg, pose.longitudeDeg, pose.altitudeMslM, &x, &y, &z);
  return std::hypot(XPLMGetDatad(position_[0]) - x, XPLMGetDatad(position_[1]) - y,
                    XPLMGetDatad(position_[2]) - z) <= 5.0 &&
         std::abs(std::remainder(XPLMGetDataf(attitude_[2]) - pose.headingDeg, 360.0F)) <= 2.0F;
}

void SimulatorCockpit::applyInstruments(const protocol::CockpitSnapshot& snapshot, bool guestFlying, bool restoring) {
  set(indicated_, snapshot.indicatedAirspeed);
  set(trueAir_, snapshot.trueAirspeed);
  set(vs_, snapshot.verticalSpeedFpm);
  set(parking_, snapshot.parkingBrake);
  const bool panelMirrorsFlaps = expandedMirrored_ && expanded_ && expanded_->mirrorsFlaps();
  if (restoring || (!b738LeversMirrored_ && !panelMirrorsFlaps)) set(flap_, snapshot.flapHandle);
  if (restoring || (!b738LeversMirrored_ && !sf50Mirrored_))
    set(gear_, static_cast<int>((snapshot.switches & 4) != 0));
  set(avionics_, static_cast<int>((snapshot.switches & 1) != 0));
  setFirst(battery_, (snapshot.switches & 2) != 0);
  if (!guestFlying && writable(mixture_)) {
    float mixture = snapshot.mixture;
    XPLMSetDatavf(mixture_, &mixture, 0, 1);
  }
  const auto lightCount = b738Mirrored_ && !restoring ? 1u : lights_.size();
  for (std::size_t i = 0; i < lightCount; ++i)
    set(lights_[i], static_cast<int>((snapshot.pose.lightBits & (1u << i)) != 0));
  for (std::size_t i = 0; i < radios_.size(); ++i) {
    if (restoring || i == 4 || snapshot.radios[i] != 0) set(radios_[i], static_cast<int>(snapshot.radios[i]));
  }
}

void SimulatorCockpit::mirror(const protocol::CockpitSnapshot& snapshot, bool guestFlying) {
  if (!physics_.active()) return;
  applyPose(snapshot.pose);
  applyInstruments(snapshot, guestFlying);
}

void SimulatorCockpit::mirrorSystems(const protocol::CockpitSystems& systems) {
  if (!physics_.active()) return;
  systemsMirrored_ = true;
  applySystems(systems, false);
}

void SimulatorCockpit::mirrorB738Panel(const protocol::B738PanelSnapshot& panel) {
  if (!physics_.active() || !b738_) return;
  b738Mirrored_ = true;
  b738_->apply(panel, !b738LeversMirrored_);
}

void SimulatorCockpit::mirrorB738Levers(const protocol::B738LeverPositions& positions, std::uint8_t mask) {
  if (!physics_.active() || !b738_) return;
  b738LeversMirrored_ = true;
  b738_->mirrorLevers(positions, mask);
}

void SimulatorCockpit::mirrorB738Overhead(const protocol::B738OverheadSnapshot& overhead, std::uint8_t pendingFuel) {
  if (!physics_.active() || !b738_) return;
  b738OverheadMirrored_ = true;
  b738_->avionics().mirror(overhead, pendingFuel);
}

void SimulatorCockpit::mirrorSf50(const protocol::Sf50Systems& systems, bool skipGear) {
  if (!physics_.active() || !sf50_) return;
  sf50Mirrored_ = true;
  sf50_->mirror(systems, skipGear);
}

bool SimulatorCockpit::mirrorPanel(const protocol::PanelState& panel, ExpandedPanel::Time now) {
  if (!physics_.active() || !expanded_ || !saved_ || !saved_->panel || !expanded_->mirror(panel, now)) return false;
  expandedMirrored_ = true;
  return true;
}

void SimulatorCockpit::applySystems(const protocol::CockpitSystems& systems, bool restoring) {
  for (std::size_t i = 0; i < standbyRadios_.size(); ++i) {
    if (restoring || systems.standbyRadios[i] != 0)
      set(standbyRadios_[i], static_cast<int>(systems.standbyRadios[i]));
  }
  set(headingBug_, systems.headingBugDeg);
  set(altitudeTarget_, systems.altitudeTargetFt);
  set(verticalSpeedTarget_, systems.verticalSpeedTargetFpm);
  set(barometer_, systems.barometerInHg);
  if ((!b738Mirrored_ && !b738LeversMirrored_) || restoring) set(speedbrake_, systems.speedbrakeHandle);
  setFirst(generator_, (systems.switches & 1) != 0);
  set(pitotHeat_, static_cast<int>((systems.switches & 2) != 0));
  set(fuelSelector_, static_cast<int>(systems.fuelSelector));
  set(transponderMode_, static_cast<int>(systems.transponderMode));
}

bool SimulatorCockpit::applyControls(const protocol::FlightControls& remote, float blend) {
  const auto count = std::clamp(integer(engines_), 0, static_cast<int>(remote.throttles.size()));
  if (!input_.active()) {
    if (!std::all_of(yoke_.begin(), yoke_.end(), writable) || (count > 0 && !writable(thrust_))) return false;
    startControls_ = controls();
    if (!input_.set("sim/operation/override/override_joystick", 1) ||
        (count > 0 && !input_.set("sim/operation/override/override_throttles", 1)) ||
        !input_.set("sim/operation/override/override_toe_brakes", 1)) {
      input_.restore();
      return false;
    }
  }
  set(yoke_[0], std::lerp(startControls_.pitch, remote.pitch, blend));
  set(yoke_[1], std::lerp(startControls_.roll, remote.roll, blend));
  set(yoke_[2], std::lerp(startControls_.yaw, remote.yaw, blend));
  set(brakes_[0], std::lerp(startControls_.leftBrake, remote.leftBrake, blend));
  set(brakes_[1], std::lerp(startControls_.rightBrake, remote.rightBrake, blend));
  set(trim_[0], std::lerp(startControls_.pitchTrim, remote.pitchTrim, blend));
  set(trim_[1], std::lerp(startControls_.rollTrim, remote.rollTrim, blend));
  set(trim_[2], std::lerp(startControls_.yawTrim, remote.yawTrim, blend));
  if (count > 0) {
    auto throttle = remote.throttles;
    auto mixture = remote.mixtures;
    auto prop = remote.propellers;
    for (std::size_t i = 0; i < throttle.size(); ++i) {
      throttle[i] = std::lerp(startControls_.throttles[i], throttle[i], blend);
      mixture[i] = std::lerp(startControls_.mixtures[i], mixture[i], blend);
      prop[i] = std::lerp(startControls_.propellers[i], prop[i], blend) * 500.0F;
    }
    XPLMSetDatavf(thrust_, throttle.data(), 0, count);
    if (writable(mixture_)) XPLMSetDatavf(mixture_, mixture.data(), 0, count);
    if (writable(prop_)) XPLMSetDatavf(prop_, prop.data(), 0, count);
  }
  return true;
}

void SimulatorCockpit::returnControls() { input_.restore(); }

void SimulatorCockpit::restore(bool restorePose, const protocol::AircraftState* departure) {
  returnControls();
  if (b738_) b738_->avionics().releaseApu();
  if (expanded_) expanded_->resetInputs();
  navigation_.release(restorePose && saved_ && physics_.active());
  if (saved_ && physics_.active() && restorePose) {
    applyPose(departure ? *departure : saved_->snapshot.pose);
    applyInstruments(saved_->snapshot, false, true);
    if (systemsMirrored_) applySystems(saved_->systems, true);
    if (b738Mirrored_ && b738_ && saved_->b738Panel) b738_->apply(*saved_->b738Panel);
    if (b738LeversMirrored_ && b738_ && saved_->b738Levers)
      b738_->mirrorLevers(*saved_->b738Levers, protocol::kB738AllLevers);
    if (b738OverheadMirrored_ && b738_ && saved_->b738Overhead) b738_->avionics().mirror(*saved_->b738Overhead);
    if (sf50Mirrored_ && sf50_ && saved_->sf50Systems) sf50_->mirror(*saved_->sf50Systems);
    if (expandedMirrored_ && expanded_ && saved_->panel) expanded_->mirror(*saved_->panel, {}, true);
  }
  physics_.restore();
  saved_.reset();
  systemsMirrored_ = false;
  b738Mirrored_ = false;
  b738LeversMirrored_ = false;
  b738OverheadMirrored_ = false;
  sf50Mirrored_ = false;
  expandedMirrored_ = false;
}

bool SimulatorCockpit::applyCommand(protocol::CockpitCommand id) {
  if (b738_ && b738_->applyCommand(id)) return true;
  for (const auto& binding : commands_) {
    if (binding.id == id && !binding.navId) {
      XPLMCommandOnce(binding.ref);
      return true;
    }
  }
  return false;
}

std::optional<protocol::CockpitCommand> SimulatorCockpit::guestCommand(XPLMCommandRef ref) const {
  if (b738_) {
    if (const auto command = b738_->commandFor(ref)) return command;
  }
  const auto binding = std::find_if(commands_.begin(), commands_.end(), [ref](const auto& entry) { return entry.ref == ref; });
  if (binding == commands_.end()) return std::nullopt;
  if (!binding->navId) return binding->id;
  int focus{};
  if (XPLMGetDatavi(gnsRadioFocus_, &focus, binding->radioIndex, 1) != 1) return std::nullopt;
  if (focus == 0) return binding->id;
  if (focus == 1) return binding->navId;
  return std::nullopt;
}
}
