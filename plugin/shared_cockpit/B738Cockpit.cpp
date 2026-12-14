#include "shared_cockpit/B738Cockpit.hpp"

#include <algorithm>
#include <cmath>

namespace xpt::shared_cockpit {
namespace {
using Command = protocol::CockpitCommand;

constexpr std::pair<Command, const char*> kB738Commands[] = {
    {Command::B738PositionLightsUp, "laminar/B738/toggle_switch/position_light_up"},
    {Command::B738PositionLightsDown, "laminar/B738/toggle_switch/position_light_down"},
    {Command::B738TaxiLightsUp, "laminar/B738/toggle_switch/taxi_light_brightness_pos_up"},
    {Command::B738TaxiLightsDown, "laminar/B738/toggle_switch/taxi_light_brightness_pos_dn"},
    {Command::B738LandingLightsAll, "laminar/B738/spring_switch/landing_lights_all"},
    {Command::B738ParkingBrake, "sim/flight_controls/park_brake_valve_toggle"},
    {Command::B738SpeedbrakeExtend, "sim/flight_controls/speed_brakes_down_one"},
    {Command::B738SpeedbrakeRetract, "sim/flight_controls/speed_brakes_up_one"},
    {Command::B738McpSpeedUp, "sim/autopilot/airspeed_up"},
    {Command::B738McpSpeedDown, "sim/autopilot/airspeed_down"},
    {Command::B738McpVerticalSpeedUp, "sim/autopilot/vertical_speed_up"},
    {Command::B738McpVerticalSpeedDown, "sim/autopilot/vertical_speed_down"},
    {Command::B738McpSpeedUnits, "laminar/B738/autopilot/change_over_press"},
    {Command::B738TransponderUp, "laminar/B738/knob/transponder_mode_up"},
    {Command::B738TransponderDown, "laminar/B738/knob/transponder_mode_dn"},
    {Command::B738TransponderIdent, "laminar/B738/push_button/transponder_ident_dn"},
    {Command::B738TransponderThousandsUp, "sim/transponder/transponder_thousands_up"},
    {Command::B738TransponderThousandsDown, "sim/transponder/transponder_thousands_down"},
    {Command::B738TransponderHundredsUp, "sim/transponder/transponder_hundreds_up"},
    {Command::B738TransponderHundredsDown, "sim/transponder/transponder_hundreds_down"},
    {Command::B738TransponderTensUp, "sim/transponder/transponder_tens_up"},
    {Command::B738TransponderTensDown, "sim/transponder/transponder_tens_down"},
    {Command::B738TransponderOnesUp, "sim/transponder/transponder_ones_up"},
    {Command::B738TransponderOnesDown, "sim/transponder/transponder_ones_down"},
};

bool writable(XPLMDataRef ref) { return ref && XPLMCanWriteDataRef(ref) != 0; }

bool inRange(float value, float min, float max) { return value >= min && value <= max; }

std::optional<int> position(XPLMDataRef ref, int min, int max) {
  const float value = XPLMGetDataf(ref);
  if (!inRange(value, static_cast<float>(min), static_cast<float>(max))) return std::nullopt;
  const auto detent = std::round(value);
  if (std::abs(value - detent) > 0.01F) return std::nullopt;
  return static_cast<int>(detent);
}
}

B738Cockpit::B738Cockpit()
    : selectedSpeed_(XPLMFindDataRef("sim/cockpit2/autopilot/airspeed_dial_kts_mach")),
      mach_(XPLMFindDataRef("sim/cockpit2/autopilot/airspeed_is_mach")),
      speedbrake_(XPLMFindDataRef("laminar/B738/flt_ctrls/speedbrake_lever")),
      landingLights_(XPLMFindDataRef("sim/cockpit2/switches/landing_lights_switch")),
      positionLights_(XPLMFindDataRef("laminar/B738/toggle_switch/position_light_pos")),
      taxiLights_(XPLMFindDataRef("laminar/B738/toggle_switch/taxi_light_brightness_pos")),
      transponderSelector_(XPLMFindDataRef("laminar/B738/knob/transponder_pos")),
      parkingValve_(XPLMFindDataRef("sim/cockpit2/controls/park_brake_valve")) {
  for (const auto& [id, name] : kB738Commands) {
    if (const auto ref = XPLMFindCommand(name)) commands_.emplace_back(id, ref);
  }
}

bool B738Cockpit::ready() const {
  return selectedSpeed_ && mach_ && speedbrake_ && landingLights_ &&
         positionLights_ && taxiLights_ && transponderSelector_ && parkingValve_ &&
         commandRef(Command::B738PositionLightsUp) && commandRef(Command::B738PositionLightsDown) &&
         commandRef(Command::B738TaxiLightsUp) && commandRef(Command::B738TaxiLightsDown) &&
         commandRef(Command::B738TransponderUp) && commandRef(Command::B738TransponderDown);
}

std::optional<protocol::B738PanelSnapshot> B738Cockpit::capture() const {
  protocol::B738PanelSnapshot panel;
  const auto exterior = position(positionLights_, -1, 1);
  const auto taxi = position(taxiLights_, 0, 2);
  const auto transponder = position(transponderSelector_, 0, 5);
  if (!exterior || !taxi || !transponder) return std::nullopt;
  panel.positionLights = *exterior;
  panel.taxiLights = *taxi;
  panel.transponderSelector = *transponder;
  panel.mach = XPLMGetDatai(mach_) != 0;
  panel.parkingValve = XPLMGetDatai(parkingValve_) != 0;
  panel.selectedSpeed = XPLMGetDataf(selectedSpeed_);
  panel.speedbrakeLever = XPLMGetDataf(speedbrake_);
  if (!inRange(panel.selectedSpeed, 0.0F, panel.mach ? 2.0F : 999.0F) ||
      !inRange(panel.speedbrakeLever, 0.0F, 1.0F)) return std::nullopt;
  const auto count = static_cast<int>(panel.landingLights.size());
  if (XPLMGetDatavf(landingLights_, panel.landingLights.data(), 0, count) != count ||
      !std::all_of(panel.landingLights.begin(), panel.landingLights.end(),
                   [](float value) { return inRange(value, 0.0F, 1.0F); })) return std::nullopt;
  return panel;
}

XPLMCommandRef B738Cockpit::commandRef(Command id) const {
  const auto entry = std::find_if(commands_.begin(), commands_.end(),
                                  [id](const auto& binding) { return binding.first == id; });
  return entry == commands_.end() ? nullptr : entry->second;
}

std::optional<Command> B738Cockpit::commandFor(XPLMCommandRef ref) const {
  const auto entry = std::find_if(commands_.begin(), commands_.end(),
                                  [ref](const auto& binding) { return binding.second == ref; });
  if (entry == commands_.end()) return std::nullopt;
  return entry->first;
}

bool B738Cockpit::applyCommand(Command id) const {
  const auto ref = commandRef(id);
  if (!ref) return false;
  XPLMCommandOnce(ref);
  return true;
}

void B738Cockpit::applyPosition(XPLMDataRef ref, int target, int minimum, int maximum,
                               Command increase, Command decrease) const {
  auto current = position(ref, minimum, maximum);
  for (int i = 0; i < maximum - minimum && current && *current != target; ++i) {
    applyCommand(*current < target ? increase : decrease);
    const auto next = position(ref, minimum, maximum);
    if (next == current) break;
    current = next;
  }
}

void B738Cockpit::apply(const protocol::B738PanelSnapshot& panel) {
  applying_ = true;
  applyPosition(positionLights_, panel.positionLights, -1, 1,
                Command::B738PositionLightsUp, Command::B738PositionLightsDown);
  applyPosition(taxiLights_, panel.taxiLights, 0, 2, Command::B738TaxiLightsDown, Command::B738TaxiLightsUp);
  applyPosition(transponderSelector_, panel.transponderSelector, 0, 5,
                Command::B738TransponderUp, Command::B738TransponderDown);
  // Only selected MCP values are mirrored. The guest keeps its local autopilot engagement state.
  if (writable(mach_)) XPLMSetDatai(mach_, panel.mach);
  if (writable(parkingValve_)) XPLMSetDatai(parkingValve_, panel.parkingValve);
  if (writable(selectedSpeed_) && (XPLMGetDatai(mach_) != 0) == panel.mach)
    XPLMSetDataf(selectedSpeed_, panel.selectedSpeed);
  if (writable(speedbrake_) && std::abs(XPLMGetDataf(speedbrake_) - panel.speedbrakeLever) > 0.001F)
    XPLMSetDataf(speedbrake_, panel.speedbrakeLever);
  if (writable(landingLights_)) {
    auto lights = panel.landingLights;
    XPLMSetDatavf(landingLights_, lights.data(), 0, static_cast<int>(lights.size()));
  }
  applying_ = false;
}
}
