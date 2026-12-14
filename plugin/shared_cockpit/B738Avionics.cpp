#include "shared_cockpit/B738Avionics.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace xpt::shared_cockpit {
namespace {
using namespace std::chrono_literals;
using protocol::B738Button;
using protocol::B738InputKind;
using protocol::B738Switch;

constexpr auto index(auto value) { return static_cast<std::size_t>(value); }

constexpr const char* kButtons[] = {
    "sim/electrical/battery_2_on", "sim/electrical/battery_2_off",
    "sim/electrical/cross_tie_on", "sim/electrical/cross_tie_off",
    "laminar/B738/switch/gen1_dn", "laminar/B738/switch/gen1_up",
    "laminar/B738/switch/gen2_dn", "laminar/B738/switch/gen2_up",
    "laminar/B738/switch/apuL_dn", "laminar/B738/switch/apuL_up",
    "laminar/B738/switch/apuR_dn", "laminar/B738/switch/apuR_up",
    "laminar/B738/toggle_switch/gpu_pos_dn", "laminar/B738/toggle_switch/gpu_pos_up",
    "laminar/B738/spring_toggle_switch/APU_start_pos_up", "laminar/B738/spring_toggle_switch/APU_start_pos_dn",
    "laminar/B738/switch/cab_util_on", "laminar/B738/switch/cab_util_off",
    "laminar/B738/switch/ife_pass_seat_on", "laminar/B738/switch/ife_pass_seat_off",
    "laminar/B738/toggle_switch/crossfeed_valve_on", "laminar/B738/toggle_switch/crossfeed_valve_off",
    "sim/flight_controls/hydraulic_eng1A_on", "sim/flight_controls/hydraulic_eng1A_off",
    "sim/flight_controls/hydraulic_eng2B_on", "sim/flight_controls/hydraulic_eng2B_off",
    "sim/flight_controls/hydraulic_acmp_on", "sim/flight_controls/hydraulic_acmp_off",
    "sim/flight_controls/hydraulic_acmp2_on", "sim/flight_controls/hydraulic_acmp2_off",
    "sim/bleed_air/engine_1_on", "sim/bleed_air/engine_1_off",
    "sim/bleed_air/engine_2_on", "sim/bleed_air/engine_2_off",
    "sim/bleed_air/apu_on", "sim/bleed_air/apu_off",
    "laminar/B738/switch/Lpack_up", "laminar/B738/switch/Lpack_dn",
    "laminar/B738/switch/Rpack_up", "laminar/B738/switch/Rpack_dn",
    "laminar/B738/switch/iso_valve_up", "laminar/B738/switch/iso_valve_dn",
    "laminar/B738/push_button/bleed_trip_reset",
    "laminar/B738/switch/Lrecirc_on", "laminar/B738/switch/Lrecirc_off",
    "laminar/B738/switch/Rrecirc_on", "laminar/B738/switch/Rrecirc_off",
    "sim/ice/wing_heat_on", "sim/ice/wing_heat_off",
    "sim/ice/inlet_heat0_on", "sim/ice/inlet_heat0_off", "sim/ice/inlet_heat1_on", "sim/ice/inlet_heat1_off",
    "laminar/B738/toggle_switch/capt_probes_pos_on", "laminar/B738/toggle_switch/capt_probes_pos_off",
    "laminar/B738/toggle_switch/fo_probes_pos_on", "laminar/B738/toggle_switch/fo_probes_pos_off",
    "sim/ice/window_heat_on", "sim/ice/window_heat_off", "sim/ice/window2_heat_on", "sim/ice/window2_heat_off",
    "sim/ice/window3_heat_on", "sim/ice/window3_heat_off", "sim/ice/window4_heat_on", "sim/ice/window4_heat_off",
    "sim/systems/yaw_damper_on", "sim/systems/yaw_damper_off",
    "sim/autopilot/fdir_command_bars_toggle", "sim/autopilot/fdir2_command_bars_toggle",
    "sim/autopilot/autothrottle_arm", "sim/autopilot/autothrottle_hard_off",
    "laminar/B738/autopilot/n1_press", "laminar/B738/autopilot/speed_press", "laminar/B738/autopilot/lvl_chg_press",
    "laminar/B738/autopilot/hdg_sel_press", "laminar/B738/autopilot/app_press", "laminar/B738/autopilot/vorloc_press",
    "laminar/B738/autopilot/lnav_press", "laminar/B738/autopilot/alt_hld_press", "laminar/B738/autopilot/vs_press",
    "laminar/B738/autopilot/vnav_press", "laminar/B738/autopilot/cmd_a_press", "laminar/B738/autopilot/cmd_b_press",
    "laminar/B738/autopilot/cws_a_press", "laminar/B738/autopilot/cws_b_press",
    "laminar/B738/autopilot/disconnect_toggle",
    "laminar/B738/autopilot/capt_autothro_disco_press", "laminar/B738/autopilot/fo_autothro_disco_press",
    "laminar/B738/autopilot/speed_intervene_press", "laminar/B738/autopilot/altitude_intervene_press",
    "laminar/B738/autopilot/capt_toga_press", "laminar/B738/autopilot/fo_toga_press"};
static_assert(std::size(kButtons) == index(B738Button::Count));

enum class ValueType { Int, Array, Float };
struct SwitchRef {
  const char* name;
  ValueType type{ValueType::Int};
  int arrayIndex{};
  int minimum{};
};
using enum ValueType;
constexpr SwitchRef kSwitches[] = {
    {"sim/cockpit2/electrical/battery_on", Array, 1},
    {"sim/cockpit2/electrical/cross_tie"},
    {"sim/cockpit2/electrical/generator_on", Array, 0},
    {"sim/cockpit2/electrical/generator_on", Array, 1},
    {"sim/cockpit2/electrical/APU_generator_on"},
    {"laminar/B738/electrical/apu_genL_status", Float},
    {"laminar/B738/electrical/apu_genR_status", Float},
    {"sim/cockpit2/electrical/GPU_generator_on"},
    {"laminar/B738/spring_toggle_switch/APU_start_pos", Float},
    {"laminar/B738/electrical/cab_util_pos", Float},
    {"laminar/B738/electrical/ife_switch_pos", Float},
    {"sim/cockpit2/fuel/fuel_tank_pump_on", Array, 0},
    {"sim/cockpit2/fuel/fuel_tank_pump_on", Array, 1},
    {"sim/cockpit2/fuel/fuel_tank_pump_on", Array, 2},
    {"laminar/B738/knobs/cross_feed", Float},
    {"sim/cockpit2/hydraulics/actuators/engine_pumpA", Array, 0},
    {"sim/cockpit2/hydraulics/actuators/engine_pumpB", Array, 1},
    {"sim/cockpit2/hydraulics/actuators/electric_hydraulic_pump_on"},
    {"sim/cockpit2/hydraulics/actuators/electric_hydraulic_pump2_on"},
    {"sim/cockpit2/bleedair/actuators/engine_bleed_sov", Array, 0},
    {"sim/cockpit2/bleedair/actuators/engine_bleed_sov", Array, 1},
    {"sim/cockpit2/bleedair/actuators/apu_bleed"},
    {"laminar/B738/pressurization/l_pack_pos", Float, 0, -1},
    {"laminar/B738/pressurization/r_pack_pos", Float, 0, -1},
    {"laminar/B738/pressurization/iso_valve_pos", Float, 0, -1},
    {"laminar/B738/pressurization/l_recirc_pos", Float},
    {"laminar/B738/pressurization/r_recirc_pos", Float},
    {"sim/cockpit2/ice/ice_surfce_heat_on"},
    {"sim/cockpit2/ice/ice_inlet_heat_on_per_engine", Array, 0},
    {"sim/cockpit2/ice/ice_inlet_heat_on_per_engine", Array, 1},
    {"laminar/B738/toggle_switch/capt_probes_pos", Float},
    {"laminar/B738/toggle_switch/fo_probes_pos", Float},
    {"sim/cockpit2/ice/ice_window_heat_on_window", Array, 0},
    {"sim/cockpit2/ice/ice_window_heat_on_window", Array, 1},
    {"sim/cockpit2/ice/ice_window_heat_on_window", Array, 2},
    {"sim/cockpit2/ice/ice_window_heat_on_window", Array, 3},
    {"sim/cockpit2/switches/yaw_damper_on"}};
static_assert(std::size(kSwitches) == protocol::kB738SwitchCount);

struct SwitchCommands {
  B738Switch control;
  B738Button increase;
  B738Button decrease;
};
constexpr SwitchCommands kMirroredCommands[] = {
    {B738Switch::Crossfeed, B738Button::CrossfeedOn, B738Button::CrossfeedOff},
    {B738Switch::PackLeft, B738Button::PackLeftDown, B738Button::PackLeftUp},
    {B738Switch::PackRight, B738Button::PackRightDown, B738Button::PackRightUp},
    {B738Switch::IsolationValve, B738Button::IsolationDown, B738Button::IsolationUp},
    {B738Switch::CaptainProbes, B738Button::CaptainProbesOn, B738Button::CaptainProbesOff},
    {B738Switch::FirstOfficerProbes, B738Button::FirstOfficerProbesOn, B738Button::FirstOfficerProbesOff}};

constexpr const char* kMcpLights[] = {
    "laminar/B738/autopilot/n1_status", "laminar/B738/autopilot/speed_status1",
    "laminar/B738/autopilot/lvl_chg_status", "laminar/B738/autopilot/vnav_status1",
    "laminar/B738/autopilot/lnav_status", "laminar/B738/autopilot/vorloc_status",
    "laminar/B738/autopilot/app_status", "laminar/B738/autopilot/hdg_sel_status",
    "laminar/B738/autopilot/alt_hld_status", "laminar/B738/autopilot/vs_status",
    "laminar/B738/autopilot/cmd_a_status", "laminar/B738/autopilot/cmd_b_status",
    "laminar/B738/autopilot/cws_a_status", "laminar/B738/autopilot/cws_b_status",
    "laminar/B738/autopilot/autothrottle_status",
    "sim/cockpit2/autopilot/flight_director_command_bars_pilot",
    "sim/cockpit2/autopilot/flight_director_command_bars_copilot"};
static_assert(std::size(kMcpLights) == protocol::kB738McpLabels.size());

constexpr const char* kCduExecLights[] = {
    "sim/cockpit2/radios/indicators/fms_exec_light_pilot",
    "sim/cockpit2/radios/indicators/fms_exec_light_copilot"};
constexpr auto kFirstFuelPump = index(B738Switch::FuelPumpLeft);

char displayCell(std::string_view character) {
  if (character == "←") return '<';
  if (character == "→") return '>';
  if (character == "↑") return '^';
  if (character == "↓") return 'v';
  if (character == "°") return '~';
  if (character == "□" || character == "☐") return '#';
  return '?';
}
}

B738Avionics::B738Avionics() {
  for (std::size_t i = 0; i < switches_.size(); ++i) switches_[i] = XPLMFindDataRef(kSwitches[i].name);
  for (std::size_t i = 0; i < mcpLights_.size(); ++i) mcpLights_[i] = XPLMFindDataRef(kMcpLights[i]);
  for (std::size_t i = 0; i < buttons_.size(); ++i) {
    buttons_[i] = XPLMFindCommand(kButtons[i]);
    if (buttons_[i]) bindings_.emplace_back(buttons_[i], protocol::B738SystemsInput{
        B738InputKind::Button, static_cast<std::uint8_t>(i), 0});
  }
  for (std::size_t unit = 0; unit < lines_.size(); ++unit) {
    const std::string prefix = "sim/cockpit2/radios/indicators/fms_cdu" + std::to_string(unit + 1) + "_text_line";
    for (std::size_t row = 0; row < lines_[unit].size(); ++row)
      lines_[unit][row] = XPLMFindDataRef((prefix + std::to_string(row)).c_str());
    execLights_[unit] = XPLMFindDataRef(kCduExecLights[unit]);
    for (std::size_t key = 0; key < cduKeys_[unit].size(); ++key) {
      std::string name = unit == 0 ? "sim/FMS/" : "sim/FMS2/";
      name += protocol::kB738CduKeys[key];
      const auto command = XPLMFindCommand(name.c_str());
      cduKeys_[unit][key] = command;
      if (command) bindings_.emplace_back(command, protocol::B738SystemsInput{
          B738InputKind::CduKey, static_cast<std::uint8_t>(key), static_cast<std::uint8_t>(unit)});
    }
  }
}

B738Avionics::~B738Avionics() { releaseApu(); }

std::uint8_t B738Avionics::readSwitch(std::size_t i) const {
  const auto ref = switches_[i];
  if (!ref) return protocol::kB738MissingSwitch;
  const auto& field = kSwitches[i];
  const int maximum = protocol::b738SwitchMaximum(static_cast<B738Switch>(i));
  int value{};
  if (field.type == Array) {
    if (XPLMGetDatavi(ref, &value, field.arrayIndex, 1) != 1) return protocol::kB738MissingSwitch;
  } else if (field.type == Int) {
    value = XPLMGetDatai(ref);
  } else {
    const auto raw = XPLMGetDataf(ref);
    if (!std::isfinite(raw)) return protocol::kB738MissingSwitch;
    value = static_cast<int>(std::round(std::clamp(raw, static_cast<float>(field.minimum),
                                                 static_cast<float>(field.minimum + maximum))));
  }
  return static_cast<std::uint8_t>(std::clamp(value - field.minimum, 0, maximum));
}

bool B738Avionics::writeSwitch(std::size_t i, std::uint8_t position) const {
  const auto ref = switches_[i];
  if (!ref || !XPLMCanWriteDataRef(ref)) return false;
  const auto& field = kSwitches[i];
  int value = position + field.minimum;
  if (field.type == Array) XPLMSetDatavi(ref, &value, field.arrayIndex, 1);
  else if (field.type == Int) XPLMSetDatai(ref, value);
  else XPLMSetDataf(ref, static_cast<float>(value));
  return true;
}

protocol::B738OverheadSnapshot B738Avionics::overhead() const {
  protocol::B738OverheadSnapshot state;
  for (std::size_t i = 0; i < switches_.size(); ++i) state.switches[i] = readSwitch(i);
  for (std::size_t i = 0; i < mcpLights_.size(); ++i) {
    if (!mcpLights_[i]) continue;
    const bool lit = i < 15 ? XPLMGetDataf(mcpLights_[i]) > 0.5F : XPLMGetDatai(mcpLights_[i]) != 0;
    if (lit) state.mcpLights |= 1u << i;
  }
  return state;
}

B738Avionics::FuelPumps B738Avionics::fuelPumps() const {
  return {readSwitch(kFirstFuelPump), readSwitch(kFirstFuelPump + 1), readSwitch(kFirstFuelPump + 2)};
}

void B738Avionics::mirror(const protocol::B738OverheadSnapshot& state, std::uint8_t pendingFuel) {
  mirroring_ = true;
  for (std::size_t i = 0; i < switches_.size(); ++i) {
    const auto target = state.switches[i];
    if (target == protocol::kB738MissingSwitch) continue;
    const auto current = readSwitch(i);
    if (current == protocol::kB738MissingSwitch || target == current) continue;
    if (i >= kFirstFuelPump && i < kFirstFuelPump + FuelPumps{}.size() && (pendingFuel & (1u << (i - kFirstFuelPump))))
      continue;
    // Use the native commands when Lua owns either the animation target or related system state.
    const auto* commands = std::find_if(std::begin(kMirroredCommands), std::end(kMirroredCommands),
        [i](const auto& entry) { return index(entry.control) == i; });
    if (commands != std::end(kMirroredCommands)) {
      const auto command = buttons_[index(target > current ? commands->increase : commands->decrease)];
      if (command) {
        for (int steps = std::abs(target - current); steps > 0; --steps) XPLMCommandOnce(command);
        continue;
      }
    }
    writeSwitch(i, target);
  }
  mirroring_ = false;
}

std::optional<protocol::B738CduScreen> B738Avionics::cdu(std::size_t unit) const {
  if (!lines_[unit].front()) return std::nullopt;
  protocol::B738CduScreen screen;
  for (std::size_t row = 0; row < lines_[unit].size(); ++row) {
    auto& cells = screen.rows[row];
    cells.fill(' ');
    if (!lines_[unit][row]) continue;
    std::array<char, protocol::kB738CduColumns * 4 + 1> bytes{};
    const auto count = XPLMGetDatab(lines_[unit][row], bytes.data(), 0, static_cast<int>(bytes.size() - 1));
    for (std::size_t column = 0, offset = 0; column < cells.size() && offset < static_cast<std::size_t>(std::max(count, 0)) &&
                                              offset < bytes.size() - 1 && bytes[offset] != '\0'; ++column) {
      const auto start = offset++;
      const auto first = static_cast<unsigned char>(bytes[start]);
      if (first >= 32 && first <= 126) {
        cells[column] = bytes[start];
        continue;
      }
      while (offset < bytes.size() - 1 && (static_cast<unsigned char>(bytes[offset]) & 0xc0u) == 0x80u) ++offset;
      cells[column] = displayCell(std::string_view(bytes.data() + start, offset - start));
    }
  }
  screen.execute = execLights_[unit] && XPLMGetDatai(execLights_[unit]) != 0;
  return screen;
}

XPLMCommandRef B738Avionics::cduKey(std::size_t unit, std::size_t key) const {
  return unit < cduKeys_.size() && key < cduKeys_[unit].size() ? cduKeys_[unit][key] : nullptr;
}

bool B738Avionics::applyInput(const protocol::B738SystemsInput& input, Time now) {
  if (input.kind == B738InputKind::FuelPump) return writeSwitch(kFirstFuelPump + input.index, input.value);
  if (input.kind == B738InputKind::ReleaseApu) {
    releaseApu();
    return true;
  }
  const auto command = input.kind == B738InputKind::CduKey ? cduKey(input.value, input.index) : buttons_[input.index];
  if (!command) return false;
  if (input.kind == B738InputKind::Button && input.index == index(B738Button::ApuDown)) {
    if (!heldApu_) {
      heldApu_ = command;
      apuDeadline_ = now + 5s;
      XPLMCommandBegin(command);
    }
  } else {
    XPLMCommandOnce(command);
  }
  return true;
}

void B738Avionics::tick(Time now) {
  if (heldApu_ && now >= apuDeadline_) releaseApu();
}

void B738Avionics::releaseApu() {
  if (const auto command = std::exchange(heldApu_, nullptr)) XPLMCommandEnd(command);
}
}
