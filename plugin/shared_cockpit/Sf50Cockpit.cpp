#include "shared_cockpit/Sf50Cockpit.hpp"

#include "xplane/PrimaryMouse.hpp"

#include <XPLMNavigation.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace xpt::shared_cockpit {
namespace {
using protocol::Sf50Panel;
using protocol::Sf50Switch;
constexpr auto slot(auto id) { return static_cast<std::size_t>(id); }

constexpr const char* kPanel[] = {
    "sim/electrical/battery_2_toggle", "sim/electrical/generator_2_toggle",
    "laminar/SF50/fuel_selector_up", "laminar/SF50/fuel_selector_dwn",
    "sim/flight_controls/park_brake_valve_toggle",
    "sim/flight_controls/landing_gear_up", "sim/flight_controls/landing_gear_down",
    "sim/lights/nav_lights_toggle", "sim/ice/inlet_heat0_tog", "sim/ice/wing_heat_tog", "sim/ice/window_heat_tog",
    "sim/operation/slider_22", "sim/operation/slider_23", "sim/operation/slider_21",
    "sim/pressurization/fan_up", "sim/pressurization/fan_down", "sim/pressurization/dump_on",
    "sim/pressurization/dump_off", "sim/operation/slider_20", "sim/oxy/crew_valve_toggle",
    "sim/autopilot/servos_toggle", "sim/autopilot/fdir_toggle", "sim/autopilot/heading",
    "sim/autopilot/altitude_hold", "sim/autopilot/vnav", "sim/autopilot/NAV", "sim/autopilot/approach",
    "sim/autopilot/return_to_level", "sim/systems/yaw_damper_toggle", "sim/autopilot/vertical_speed",
    "sim/autopilot/nose_up", "sim/autopilot/nose_down", "sim/autopilot/level_change", "sim/instruments/barometer_2992"
};
static_assert(std::size(kPanel) == slot(Sf50Panel::Count));

struct SwitchRef {
  const char* name;
  int arrayIndex{-1};
  int maximum{1};
};
constexpr SwitchRef kSwitches[] = {
    {"sim/cockpit2/electrical/battery_on", 1},
    {"sim/cockpit2/electrical/generator_on", 1},
    {"sim/cockpit2/controls/park_brake_valve"},
    {"sim/cockpit2/controls/gear_handle_request"},
    {"sim/cockpit2/switches/custom_slider_on", 20},
    {"sim/cockpit2/pressurization/actuators/fan_setting", -1, 2},
    {"sim/cockpit2/pressurization/actuators/dump_all_on"},
    {"sim/cockpit2/oxygen/actuators/demand_flow_setting", -1, 2},
    {"sim/cockpit2/oxygen/actuators/o2_valve_on"},
    {"sim/cockpit2/ice/ice_inlet_heat_on_per_engine", 0},
    {"sim/cockpit2/ice/ice_surfce_heat_on"},
    {"sim/cockpit2/ice/ice_tail_heat_on"},
    {"sim/cockpit2/ice/ice_window_heat_on_window", 0},
    {"sim/cockpit2/switches/custom_slider_on", 21},
    {"sim/cockpit2/switches/custom_slider_on", 22},
    {"sim/cockpit2/switches/yaw_damper_on"}
};
static_assert(std::size(kSwitches) == protocol::kSf50SwitchCount);
constexpr const char* kModes[] = {
    "sim/cockpit2/autopilot/flight_director_mode", "sim/cockpit2/autopilot/flight_director_mode",
    "sim/cockpit2/autopilot/heading_status", "sim/cockpit2/autopilot/nav_status",
    "sim/cockpit2/autopilot/gpss_status", "sim/cockpit2/autopilot/altitude_hold_status",
    "sim/cockpit2/autopilot/approach_status", "sim/cockpit2/autopilot/glideslope_status",
    "sim/cockpit2/autopilot/vnav_status", "sim/cockpit2/autopilot/vvi_status",
    "sim/cockpit2/autopilot/speed_status"
};
static_assert(std::size(kModes) == protocol::kSf50ApLabels.size());

bool writable(XPLMDataRef ref) { return ref && XPLMCanWriteDataRef(ref) != 0; }
}

Sf50Cockpit::Sf50Cockpit()
    : gearAnimation_(XPLMFindDataRef("sim/cockpit2/controls/gear_handle_animation")),
      externalView_(XPLMFindDataRef("sim/graphics/view/view_is_external")) {
  for (std::size_t i = 0; i < panel_.size(); ++i) {
    panel_[i] = XPLMFindCommand(kPanel[i]);
    if (panel_[i]) bindings_.emplace_back(panel_[i], protocol::Sf50Input{0, static_cast<std::uint8_t>(i)});
  }
  for (std::size_t i = 0; i < switches_.size(); ++i) switches_[i] = XPLMFindDataRef(kSwitches[i].name);
  for (std::size_t i = 0; i < modes_.size(); ++i) modes_[i] = XPLMFindDataRef(kModes[i]);
  for (std::size_t unit = 0; unit < gps_.size(); ++unit) {
    const std::string prefix = unit == 0 ? "sim/GPS/g1000n1_" : "sim/GPS/g1000n3_";
    for (std::size_t i = 0; i < gps_[unit].size(); ++i) {
      std::string command = prefix;
      command += protocol::kSf50GpsKeys[i];
      gps_[unit][i] = XPLMFindCommand(command.c_str());
      if (gps_[unit][i])
        bindings_.emplace_back(gps_[unit][i],
                               protocol::Sf50Input{static_cast<std::uint8_t>(unit + 1), static_cast<std::uint8_t>(i)});
    }
  }
}

bool Sf50Cockpit::ready() const {
  return panel_[slot(Sf50Panel::FuelSelectorUp)] && panel_[slot(Sf50Panel::FuelSelectorDown)] &&
         panel_[slot(Sf50Panel::GearUp)] && panel_[slot(Sf50Panel::GearDown)] && gearAnimation_;
}

bool Sf50Cockpit::mouseInCockpit() const {
  return externalView_ && !XPLMGetDatai(externalView_) && xplane::primaryMouseDownInSimulator();
}

std::optional<bool> Sf50Cockpit::gearLeverDown() const {
  if (!gearAnimation_) return std::nullopt;
  const auto position = XPLMGetDataf(gearAnimation_);
  if (!std::isfinite(position) || (position > 0.2F && position < 0.8F)) return std::nullopt;
  return position >= 0.8F;
}

protocol::Sf50Systems Sf50Cockpit::systems() const {
  protocol::Sf50Systems snapshot;
  for (std::size_t i = 0; i < switches_.size(); ++i) {
    if (!switches_[i]) continue;
    const auto& field = kSwitches[i];
    int value{};
    if (field.arrayIndex >= 0) {
      if (XPLMGetDatavi(switches_[i], &value, field.arrayIndex, 1) != 1) continue;
    } else {
      value = XPLMGetDatai(switches_[i]);
    }
    if (value >= 0 && value <= field.maximum) snapshot.positions[i] = static_cast<std::uint8_t>(value);
  }
  const int fd = modes_[0] ? XPLMGetDatai(modes_[0]) : 0;
  if (fd >= 2) snapshot.modes |= 2u;
  if (fd >= 1) snapshot.modes |= 2u << 2;
  for (std::size_t i = 2; i < modes_.size(); ++i) {
    if (modes_[i]) snapshot.modes |= static_cast<std::uint32_t>(std::clamp(XPLMGetDatai(modes_[i]), 0, 2)) << (2 * i);
  }
  return snapshot;
}

protocol::Sf50Route Sf50Cockpit::route() const {
  protocol::Sf50Route route;
  const int count = std::clamp(XPLMCountFMSEntries(), 0, static_cast<int>(protocol::kSf50MaxPlanLegs));
  const int destination = XPLMGetDestinationFMSEntry();
  route.total = static_cast<std::uint8_t>(count);
  if (destination >= 0 && destination < count) route.active = static_cast<std::uint8_t>(destination);
  const int capacity = static_cast<int>(protocol::kSf50RouteLegs);
  const int first = std::clamp(route.active == protocol::kSf50Unavailable ? 0 : route.active - 8,
                               0, std::max(0, count - capacity));
  route.first = static_cast<std::uint8_t>(first);
  for (int i = first; i < std::min(first + capacity, count); ++i) {
    protocol::Sf50RouteLeg leg;
    std::array<char, 256> ident{};
    XPLMGetFMSEntryInfo(i, nullptr, ident.data(), nullptr, &leg.feet, nullptr, nullptr);
    for (std::size_t cell = 0; cell < leg.ident.size() && ident[cell] != '\0'; ++cell) leg.ident[cell] = ident[cell];
    route.legs.push_back(leg);
  }
  return route;
}

bool Sf50Cockpit::apply(protocol::Sf50Input input, bool onGround) const {
  XPLMCommandRef command{};
  if (input.panel == 0) {
    if (input.action == slot(Sf50Panel::GearUp) && onGround) return false;
    command = panel_[input.action];
  } else {
    command = gps_[input.panel - 1][input.action];
  }
  if (!command) return false;
  XPLMCommandOnce(command);
  return true;
}

void Sf50Cockpit::mirror(const protocol::Sf50Systems& snapshot, bool skipGear) {
  applying_ = true;
  for (std::size_t i = 0; i < switches_.size(); ++i) {
    int value = snapshot.positions[i];
    if (value == protocol::kSf50Unavailable) continue;
    auto ref = switches_[i];
    if (i == slot(Sf50Switch::GearDown)) {
      if (skipGear) continue;
      if (ref && XPLMGetDatai(ref) != value)
        XPLMCommandOnce(panel_[slot(value == 1 ? Sf50Panel::GearDown : Sf50Panel::GearUp)]);
      if (writable(gearAnimation_)) XPLMSetDataf(gearAnimation_, static_cast<float>(value));
    } else if (writable(ref)) {
      if (kSwitches[i].arrayIndex >= 0) XPLMSetDatavi(ref, &value, kSwitches[i].arrayIndex, 1);
      else XPLMSetDatai(ref, value);
    }
  }
  applying_ = false;
}
}
