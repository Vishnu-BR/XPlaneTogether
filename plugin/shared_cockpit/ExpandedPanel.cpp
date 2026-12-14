#include "shared_cockpit/ExpandedPanel.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "xplane/PrimaryMouse.hpp"

#include <algorithm>
#include <cmath>

namespace xpt::shared_cockpit {
namespace {
using namespace std::chrono_literals;
using protocol::kPanelUnavailable;
using protocol::PanelEvent;

bool writable(XPLMDataRef ref) { return ref && XPLMCanWriteDataRef(ref) != 0; }
}

ExpandedPanel::ExpandedPanel(std::string_view airframe)
    : externalView_(XPLMFindDataRef("sim/graphics/view/view_is_external")) {
  if (airframe == aircraft::kStockC172SpAirframe) addC172();
  else if (airframe == aircraft::kStockB738Airframe) addB738();
  else if (airframe == aircraft::kStockSf50Airframe) addSf50();
}

ExpandedPanel::~ExpandedPanel() { resetInputs(); }

bool ExpandedPanel::ready() const {
  return localReady_ && !fields_.empty() && fields_.size() <= protocol::kPanelMaxFields && commands_.size() <= 256;
}

void ExpandedPanel::addCommand(const char* name, bool held, const char* guard, int guardIndex, bool localFeedback) {
  const auto guardRef = guard ? XPLMFindDataRef(guard) : nullptr;
  const auto ref = !guard || guardRef ? XPLMFindCommand(name) : nullptr;
  commands_.push_back({ref, held, localFeedback, guardRef, guardIndex, std::nullopt});
}

void ExpandedPanel::addField(const char* name, ValueType type, Sharing sharing, int arrayIndex, float minimum,
                              float step, std::uint16_t steps, const char* status) {
  fields_.push_back({XPLMFindDataRef(name), type, sharing, arrayIndex, minimum, step, steps, status});
}

void ExpandedPanel::addC172() {
  using enum Sharing;
  using enum ValueType;
  localReady_ = XPLMFindDataRef("laminar/c172/knob_EGT");
  mirrorsFlaps_ = XPLMFindDataRef("sim/cockpit2/controls/flap_handle_request_ratio") != nullptr;
  for (const auto* name : {
      "laminar/c172/fuel_selector_up", "laminar/c172/fuel_selector_dwn", "laminar/c172/ignition_down",
      "sim/starters/shut_down", "sim/ice/alternate_static_port", "sim/electrical/cross_tie_on", "sim/electrical/cross_tie_off",
      "sim/electrical/generator_1_on", "sim/electrical/generator_1_off", "sim/fuel/fuel_pumps_on", "sim/fuel/fuel_pumps_off",
      "sim/ice/pitot_heat0_on", "sim/ice/pitot_heat0_off", "sim/lights/beacon_lights_on", "sim/lights/beacon_lights_off",
      "sim/lights/strobe_lights_on", "sim/lights/strobe_lights_off", "sim/lights/nav_lights_on", "sim/lights/nav_lights_off",
      "sim/lights/taxi_lights_on", "sim/lights/taxi_lights_off", "sim/lights/landing_lights_on", "sim/lights/landing_lights_off",
      "sim/autopilot/hsi_select_gps", "sim/autopilot/hsi_select_nav_1", "sim/autopilot/heading", "sim/autopilot/hdg_nav",
      "sim/autopilot/NAV", "sim/autopilot/approach", "sim/autopilot/back_course", "sim/autopilot/altitude_hold",
      "sim/autopilot/alt_vs", "sim/autopilot/vertical_speed", "sim/autopilot/vertical_speed_up", "sim/autopilot/vertical_speed_down",
      "sim/instruments/ah_ref_up", "sim/instruments/ah_ref_down", "sim/instruments/DG_sync_down", "sim/instruments/DG_sync_up",
      "sim/instruments/barometer_2992", "sim/instruments/timer_mode", "sim/instruments/timer_reset",
      "sim/instruments/timer_start_stop", "sim/radios/obs1_down", "sim/radios/obs1_up",
      "sim/radios/copilot_obs2_down", "sim/radios/copilot_obs2_up", "sim/radios/adf1_card_up", "sim/radios/adf1_card_down",
      "sim/radios/stby_adf1_ones_tens_up", "sim/radios/stby_adf1_ones_tens_down",
      "sim/radios/stby_adf1_hundreds_thous_up", "sim/radios/stby_adf1_hundreds_thous_down", "sim/radios/adf1_standy_flip",
      "sim/annunciator/marker_beacon_mute_or_off", "sim/annunciator/marker_beacon_sens_toggle", "sim/annunciator/test_all_annunciators",
      "sim/audio_panel/monitor_audio_com1", "sim/audio_panel/monitor_audio_com2",
      "sim/audio_panel/transmit_audio_com1", "sim/audio_panel/transmit_audio_com2", "sim/audio_panel/monitor_audio_dme",
      "sim/audio_panel/monitor_audio_nav1", "sim/audio_panel/monitor_audio_nav2",
      "sim/audio_panel/monitor_audio_adf1", "sim/audio_panel/monitor_audio_adf2"}) addCommand(name);
  addCommand("laminar/c172/ignition_up", true);
  for (const auto* prefix : {"sim/GPS/g430n1_", "sim/GPS/g430n2_"}) {
    for (const auto* key : {"cdi", "cursor", "direct", "ent", "fpl", "menu", "msg", "obs", "proc",
                            "chapter_up", "chapter_dn", "page_up", "page_dn", "vvol", "cvol"})
      addCommand((std::string(prefix) + key).c_str());
    for (const auto* key : {"zoom_in", "zoom_out"})
      addCommand((std::string(prefix) + key).c_str(), false, nullptr, -1, true);
    addCommand((std::string(prefix) + "clr").c_str(), true);
  }
  addCommand("sim/GPS/g430n1_vnav");

  for (int i = 0; i < 4; ++i)
    addField("sim/cockpit2/switches/panel_brightness_ratio", FloatArray, Mouse, i, 0, .025F, 40);
  for (int i = 0; i < 3; ++i)
    addField("sim/cockpit2/switches/instrument_brightness_ratio", FloatArray, Mouse, i, 0, .025F, 40);
  for (const auto* name : {"audio_volume_nav1", "audio_volume_nav2", "audio_volume_com1", "audio_volume_com2"})
    addField((std::string("sim/cockpit2/radios/actuators/") + name).c_str(), Float, Mouse, -1, 0, .025F, 40);
  addField("sim/cockpit2/radios/actuators/adf1_power", Int, Mouse, -1, 0, 1, 4);
  addField("sim/cockpit2/radios/actuators/adf1_frequency_hz", Int, Mirror, -1, 0, 1, 25000);
  addField("sim/cockpit2/radios/actuators/adf1_standby_frequency_hz", Int, Mirror, -1, 0, 1, 25000);
  for (const auto* ref : {"sim/cockpit2/radios/actuators/nav1_obs_deg_mag_pilot",
                         "sim/cockpit2/radios/actuators/nav2_obs_deg_mag_copilot",
                         "sim/cockpit2/radios/actuators/adf1_card_heading_deg_mag_pilot"})
    addField(ref, Float, Mirror, -1, 0, 1, 360);
  addField("sim/cockpit2/controls/flap_handle_request_ratio", Float, Mouse, -1, 0, .01F, 100);
  addField("laminar/c172/knob_EGT", Float, Mouse, -1, 0, .01F, 100);
  addField("laminar/c172/knob_TAS", Float, Mouse, -1, -1, .01F, 200);
  addField("laminar/c172/knob_OAT", Float, Mouse, -1, 0, 1, 2);
  addField("sim/cockpit2/electrical/cross_tie", Int, Mirror, -1, 0, 1, 1);
  addField("sim/cockpit2/engine/actuators/fuel_pump_on", IntArray, Mirror, 0, 0, 1, 1);
  addField("sim/cockpit2/radios/actuators/HSI_source_select_pilot", Int, Mirror, -1, 0, 1, 2);
  addField("sim/cockpit2/engine/actuators/ignition_key", IntArray, Readback, 0, 0, 1, 4, "Ignition key");
  addField("sim/cockpit2/engine/indicators/engine_speed_rpm", FloatArray, Readback, 0, 0, 10, 500, "Engine RPM");
}

void ExpandedPanel::addB738() {
  using enum Sharing;
  using enum ValueType;
  localReady_ = XPLMFindDataRef("laminar/B738/spring_knob/starter_1");
  for (const auto* name : {
      "laminar/B738/knob/starter1_up", "laminar/B738/knob/starter1_dn", "laminar/B738/knob/starter2_up",
      "laminar/B738/knob/starter2_dn", "sim/flight_controls/brakes_up_auto", "sim/flight_controls/brakes_dn_auto",
      "laminar/B738/push_button/fire_bell_light1", "laminar/B738/push_button/fire_bell_light2",
      "laminar/B738/push_button/cargo_fire_test_push",
      "sim/instruments/EFIS_mode_up", "sim/instruments/EFIS_mode_dn", "sim/instruments/EFIS_copilot_mode_up",
      "sim/instruments/EFIS_copilot_mode_dn", "sim/instruments/minimum_up", "sim/instruments/minimum_down",
      "sim/instruments/minimum_copilot_up", "sim/instruments/minimum_copilot_down",
      "laminar/B738/MFD_control/push_button/ENG_press", "laminar/B738/MFD_control/push_button/SYS_press",
      "laminar/B738/toggle_switch/bright_test_up", "laminar/B738/toggle_switch/bright_test_dn",
      "laminar/B738/standby_instr/brightness_pos_press", "laminar/B738/standby_instr/brightness_neg_press",
      "laminar/B738/toggle_switch/compass_brightness_rgt", "laminar/B738/toggle_switch/compass_brightness_lft",
      "sim/radios/obs_HSI_up", "sim/radios/obs_HSI_down", "sim/radios/copilot_obs_HSI_up", "sim/radios/copilot_obs_HSI_down",
      "sim/instruments/barometer_stby_up", "sim/instruments/barometer_stby_down",
      "sim/systems/wipers_up", "sim/systems/wipers_dn", "sim/systems/wipers2_up", "sim/systems/wipers2_dn",
      "laminar/B738/knob/dc_power_up", "laminar/B738/knob/dc_power_dn", "laminar/B738/knob/ac_power_up",
      "laminar/B738/knob/ac_power_dn", "laminar/B738/toggle_switch/vhf_nav_source_rgt", "laminar/B738/toggle_switch/vhf_nav_source_lft",
      "laminar/B738/toggle_switch/seatbelt_sign_up", "laminar/B738/toggle_switch/seatbelt_sign_dn",
      "laminar/B738/push_button/switch_freq_nav1_press", "laminar/B738/push_button/switch_freq_nav2_press",
      "laminar/B738/knob/n1_set_mode_rgt", "laminar/B738/knob/n1_set_mode_lft",
      "laminar/B738/knob/n1_set_rgt", "laminar/B738/knob/n1_set_lft",
      "laminar/B738/wxr_radar/norm", "laminar/B738/wxr_radar/test"}) addCommand(name);
  for (int i = 0; i < 8; ++i)
    addCommand(("laminar/B738/guard_cover0" + std::to_string(i)).c_str(), false, nullptr, -1, true);
  constexpr auto kGuardRef = "laminar/B738/button_switch/guard_cover_pos";
  addCommand("laminar/B738/one_way_switch/pax_oxy_norm", false, kGuardRef, 7);
  addCommand("laminar/B738/one_way_switch/pax_oxy_on", false, kGuardRef, 7);
  addCommand("laminar/B738/toggle_switch/emer_exit_lights_up", false, kGuardRef, 5);
  addCommand("laminar/B738/toggle_switch/emer_exit_lights_dn", false, kGuardRef, 5);
  addCommand("laminar/B738/toggle_switch/elt_arm", false, kGuardRef, 6);
  addCommand("laminar/B738/toggle_switch/elt_on", false, kGuardRef, 6);
  addCommand("laminar/B738/one_way_switch/drive_disconnect1", false, kGuardRef, 2);
  addCommand("laminar/B738/one_way_switch/drive_disconnect1_off", false, kGuardRef, 2);
  addCommand("laminar/B738/one_way_switch/drive_disconnect2", false, kGuardRef, 3);
  addCommand("laminar/B738/one_way_switch/drive_disconnect2_off", false, kGuardRef, 3);
  for (const auto* prefix : {"laminar/B738/fire/engine01/", "laminar/B738/fire/engine02/", "laminar/B738/fire/apu/"}) {
    for (const auto* suffix : {"ext_switch_arm", "ext_switch_L", "ext_switch_R"})
      addCommand((std::string(prefix) + suffix).c_str());
  }
  addCommand("laminar/B738/toggle_switch/fire_test_rgt", true);
  addCommand("laminar/B738/toggle_switch/fire_test_lft", true);
  addCommand("laminar/B738/toggle_switch/exting_test_rgt", true);
  addCommand("laminar/B738/toggle_switch/exting_test_lft", true);
  for (const auto* prefix : {"laminar/B738/rtp_L/", "laminar/B738/rtp_R/"}) {
    for (const auto* key : {"off_switch", "vhf_1/sel_switch", "vhf_2/sel_switch", "vhf_3/sel_switch", "hf_1/sel_switch",
                            "hf_2/sel_switch", "am/sel_switch", "freq_txfr/sel_switch", "freq_MHz/sel_dial_up",
                            "freq_MHz/sel_dial_dn", "freq_khz/sel_dial_up", "freq_khz/sel_dial_dn"})
      addCommand((std::string(prefix) + key).c_str());
  }
  for (const auto* seat : {"capt/", "fo/"}) {
    const auto prefix = std::string("laminar/B738/EFIS_control/") + seat;
    for (const auto* suffix : {"minimums_baro_sel", "minimums_radio_sel", "baro_in_hpa_up", "baro_in_hpa_dn",
                              "vor1_off_up", "vor1_off_dn", "vor2_off_up", "vor2_off_dn", "push_button/arpt_press",
                              "push_button/ctr_press", "push_button/data_press", "push_button/fpv_press",
                              "push_button/mtrs_press", "push_button/pos_press", "push_button/rst_press",
                              "push_button/sta_press", "push_button/std_press", "push_button/terr_press",
                              "push_button/tfc_press", "push_button/wpt_press", "push_button/wxr_press"})
      addCommand((prefix + suffix).c_str());
  }

  const auto addBothEfis = [this](const char* name, ValueType type, Sharing sharing, float minimum, float step,
                                   std::uint16_t steps) {
    const auto ref = std::string("sim/cockpit2/EFIS/") + name;
    addField(ref.c_str(), type, sharing, -1, minimum, step, steps);
    addField((ref + "_copilot").c_str(), type, sharing, -1, minimum, step, steps);
  };
  addBothEfis("map_range", Int, Mouse, 0, 1, 7);
  addBothEfis("map_mode", Int, Mirror, 0, 1, 4);
  for (const auto* overlay : {"map_mode_is_HSI", "EFIS_weather_on", "EFIS_terrain_on", "EFIS_vor_on", "EFIS_data_on",
                             "EFIS_airport_on", "EFIS_fix_on", "EFIS_tcas_on", "EFIS_ndb_on"})
    addBothEfis(overlay, Int, Mirror, 0, 1, 1);
  addBothEfis("EFIS_weather_alpha", Float, Mouse, 0, .025F, 40);
  addBothEfis("EFIS_weather_gain", Float, Mouse, 0, .05F, 40);
  addBothEfis("EFIS_weather_alt", Float, Mouse, -1000, 1000, 46);
  addField("sim/cockpit2/switches/auto_brake_level", Int, Mirror, -1, 0, 1, 5);
  for (int i = 0; i < 2; ++i)
    addField("sim/cockpit2/switches/wiper_speed_switch", IntArray, Mirror, i, 0, 1, 3);
  addField("laminar/B738/knob/ac_power", Float, Mirror, -1, 0, 1, 6);
  addField("laminar/B738/knob/dc_power", Float, Mirror, -1, 0, 1, 6);
  addField("laminar/B738/toggle_switch/seatbelt_sign_pos", Float, Mirror, -1, 0, 1, 2);
  addField("sim/cockpit2/radios/actuators/hsi_obs_deg_mag_pilot", Float, Mirror, -1, 0, 1, 360);
  addField("sim/cockpit2/radios/actuators/hsi_obs_deg_mag_copilot", Float, Mirror, -1, 0, 1, 360);
  addField("laminar/B738/pressurization/knobs/landing_alt", Float, Mouse, -1, -1000, 50, 300);
  addField("sim/cockpit2/pressurization/actuators/max_allowable_altitude_ft", Float, Mouse, -1, -1000, 500, 86);
  addField("laminar/B738/air/cont_cab_temp/rheostat", Float, Mouse, -1, 0, .05F, 20);
  addField("laminar/B738/air/aft_cab_temp/rheostat", Float, Mouse, -1, 0, .05F, 20);
  for (int i : {0, 1, 2, 3, 4, 5, 10, 11})
    addField("sim/cockpit2/switches/instrument_brightness_ratio", FloatArray, Mouse, i, 0, .025F, 40);
  for (const auto* name : {"panel_lighting1", "panel_lighting2", "panel_lighting3", "panel_lighting4"})
    addField((std::string("laminar/B738/rheos/") + name).c_str(), Float, Mouse, -1, 0, .025F, 40);
  addField("laminar/B738/spring_knob/starter_1", Float, Readback, -1, -1, 1, 3, "Starter 1");
  addField("laminar/B738/spring_knob/starter_2", Float, Readback, -1, -1, 1, 3, "Starter 2");
  addField("laminar/B738/engine/slider/condition_lever1_target", Float, HostPosition, -1, 0, 1, 1, "Fuel lever 1");
  addField("laminar/B738/engine/slider/condition_lever2_target", Float, HostPosition, -1, 0, 1, 1, "Fuel lever 2");
  addField("laminar/B738/fire/engine01/ext_switch/pos_arm", Float, Readback, -1, 0, 1, 1, "Engine 1 fire handle");
  addField("laminar/B738/fire/engine02/ext_switch/pos_arm", Float, Readback, -1, 0, 1, 1, "Engine 2 fire handle");
  addField("laminar/B738/fire/apu/ext_switch/pos_arm", Float, Readback, -1, 0, 1, 1, "APU fire handle");
  addField("sim/cockpit2/engine/indicators/N2_percent", FloatArray, Readback, 0, 0, 1, 120, "Engine 1 N2 percent");
  addField("sim/cockpit2/engine/indicators/N2_percent", FloatArray, Readback, 1, 0, 1, 120, "Engine 2 N2 percent");
  addField("laminar/B738/toggle_switch/emer_exit_lights", Float, Mirror, -1, 0, 1, 2);
  for (int i = 0; i < 8; ++i) addField(kGuardRef, FloatArray, Mirror, i, 0, .05F, 20);
  addField("laminar/B738/one_way_switch/pax_oxy_pos", Float, Readback, -1, 0, 1, 1, "Passenger oxygen");
}

void ExpandedPanel::addSf50() {
  using enum Sharing;
  using enum ValueType;
  localReady_ = XPLMFindDataRef("laminar/SF50/ignition_position");
  for (const auto* name : {"laminar/SF50/ignition_up", "laminar/SF50/ignition_down",
                           "laminar/SF50/eng_start_stop_toggle",
                           "sim/flight_controls/deploy_parachute", "sim/GPS/G1000_display_reversion",
                           "sim/instruments/panel_bright_up", "sim/instruments/panel_bright_down",
                           "sim/instruments/instrument_bright_up", "sim/instruments/instrument_bright_down",
                           "sim/annunciator/test_all_annunciators"}) addCommand(name);
  addCommand("sim/operation/slider_24", false, nullptr, -1, true);
  addCommand("sim/engines/fire_ext_1_on", false, "sim/cockpit2/switches/custom_slider_on", 23);
  addCommand("sim/engines/fire_ext_1_off");
  for (const auto* unit : {"sim/GPS/g1000n1_", "sim/GPS/g1000n3_"}) {
    const std::string prefix(unit);
    for (const auto* key : {"pan_up", "pan_down", "pan_left", "pan_right", "pan_up_left", "pan_up_right",
                           "pan_down_left", "pan_down_right", "pan_push", "range_up", "range_down"})
      addCommand((prefix + key).c_str(), false, nullptr, -1, true);
    addCommand((prefix + "cvol").c_str());
    addCommand((prefix + "nvol").c_str());
    for (int i = 1; i <= 12; ++i) addCommand((prefix + "softkey" + std::to_string(i)).c_str());
  }
  for (int i = 0; i < 4; ++i) {
    addField("sim/cockpit2/switches/instrument_brightness_ratio", FloatArray, Mirror, i, 0, .025F, 40);
    addField("sim/cockpit2/switches/panel_brightness_ratio", FloatArray, Mirror, i, 0, .025F, 40);
  }
  addField("sim/cockpit2/switches/custom_slider_on", IntArray, Mirror, 23, 0, 1, 1);
  addField("laminar/SF50/ignition_position", Float, Readback, -1, 0, 1, 1, "Engine ignition");
  addField("sim/cockpit2/engine/indicators/N2_percent", FloatArray, Readback, 0, 0, 1, 120, "Engine N2 percent");
  addField("sim/cockpit2/annunciators/engine_fires", IntArray, Readback, 0, 0, 1, 1, "Engine fire warning");
  addField("sim/cockpit2/switches/parachute_deploy", Int, Readback, -1, 0, 1, 1, "CAPS deployed");
}

std::vector<XPLMCommandRef> ExpandedPanel::bindings() const {
  std::vector<XPLMCommandRef> result;
  for (const auto& button : commands_) if (button.command) result.push_back(button.command);
  return result;
}

std::optional<protocol::PanelInput> ExpandedPanel::event(XPLMCommandRef command, XPLMCommandPhase phase) const {
  if (phase == xplm_CommandContinue) return std::nullopt;
  const auto button = std::find_if(commands_.begin(), commands_.end(),
                                  [command](const auto& item) { return item.command == command; });
  if (button == commands_.end() || (phase == xplm_CommandEnd && !button->held)) return std::nullopt;
  return protocol::PanelInput{phase == xplm_CommandEnd ? PanelEvent::Release : PanelEvent::Press,
                              static_cast<std::uint8_t>(button - commands_.begin()), 0};
}

bool ExpandedPanel::localFeedback(XPLMCommandRef command) const {
  return std::any_of(commands_.begin(), commands_.end(), [command](const auto& item) {
    return item.command == command && item.localFeedback;
  });
}

std::uint16_t ExpandedPanel::read(const Field& field) {
  if (!field.ref) return kPanelUnavailable;
  float value{};
  int integer{};
  switch (field.type) {
    case ValueType::Int: value = static_cast<float>(XPLMGetDatai(field.ref)); break;
    case ValueType::IntArray:
      if (XPLMGetDatavi(field.ref, &integer, field.arrayIndex, 1) != 1) return kPanelUnavailable;
      value = static_cast<float>(integer);
      break;
    case ValueType::Float: value = XPLMGetDataf(field.ref); break;
    case ValueType::FloatArray:
      if (XPLMGetDatavf(field.ref, &value, field.arrayIndex, 1) != 1) return kPanelUnavailable;
      break;
  }
  if (!std::isfinite(value)) return kPanelUnavailable;
  const auto position = std::round((value - field.minimum) / field.step);
  if (position < 0 || position > field.steps) return kPanelUnavailable;
  return static_cast<std::uint16_t>(position);
}

bool ExpandedPanel::write(const Field& field, std::uint16_t position) {
  if (position > field.steps || field.sharing == Sharing::Readback || !writable(field.ref)) return false;
  const float value = field.minimum + field.step * position;
  int integer = static_cast<int>(std::lround(value));
  float real = value;
  switch (field.type) {
    case ValueType::Int: XPLMSetDatai(field.ref, integer); break;
    case ValueType::IntArray: XPLMSetDatavi(field.ref, &integer, field.arrayIndex, 1); break;
    case ValueType::Float: XPLMSetDataf(field.ref, value); break;
    case ValueType::FloatArray: XPLMSetDatavf(field.ref, &real, field.arrayIndex, 1); break;
  }
  return true;
}

protocol::PanelState ExpandedPanel::capture() const {
  protocol::PanelState state;
  state.reserve(fields_.size());
  for (const auto& field : fields_) state.push_back(read(field));
  return state;
}

std::vector<std::string> ExpandedPanel::readback(const protocol::PanelState& state) const {
  std::vector<std::string> lines;
  if (state.size() != fields_.size()) return lines;
  for (std::size_t i = 0; i < fields_.size(); ++i) {
    const auto& field = fields_[i];
    if (field.status && state[i] <= field.steps) {
      const auto value = static_cast<int>(std::lround(field.minimum + state[i] * field.step));
      const auto label = field.steps == 1 ? (value ? "On" : "Off") : std::to_string(value);
      lines.push_back(std::string(field.status) + "  " + label);
    }
  }
  return lines;
}

bool ExpandedPanel::apply(protocol::PanelInput input, Time now) {
  if (input.event == PanelEvent::Position) {
    if (input.control >= fields_.size()) return false;
    const auto sharing = fields_[input.control].sharing;
    if (sharing != Sharing::Mouse && sharing != Sharing::HostPosition) return false;
    return write(fields_[input.control], input.position);
  }
  if (input.control >= commands_.size()) return false;
  auto& button = commands_[input.control];
  if (!button.command) return false;
  if (input.event == PanelEvent::Release) {
    end(button);
    return button.held;
  }
  if (button.guard) {
    if (XPLMGetDataRefTypes(button.guard) & xplmType_FloatArray) {
      float open{};
      if (XPLMGetDatavf(button.guard, &open, button.guardIndex, 1) != 1 || open < 0.5F) return false;
    } else {
      int open{};
      if (XPLMGetDatavi(button.guard, &open, button.guardIndex, 1) != 1 || !open) return false;
    }
  }
  if (button.held) {
    if (button.deadline) return false;
    button.deadline = now + 8s;
    XPLMCommandBegin(button.command);
  } else {
    XPLMCommandOnce(button.command);
  }
  return true;
}

bool ExpandedPanel::mirror(const protocol::PanelState& state, Time now, bool restore) {
  if (state.size() != fields_.size()) return false;
  for (std::size_t i = 0; i < fields_.size(); ++i)
    if (state[i] != kPanelUnavailable && state[i] > fields_[i].steps) return false;
  for (std::size_t i = 0; i < fields_.size(); ++i) {
    auto& field = fields_[i];
    const auto value = state[i];
    if (field.sharing == Sharing::Readback || value == kPanelUnavailable) continue;
    if (restore || (field.pending && (now >= field.expires || (field.sent && value == *field.pending))))
      field.pending.reset();
    const auto current = read(field);
    if ((!field.pending && field.sharing != Sharing::HostPosition && current != value) ||
        (restore && field.sharing == Sharing::HostPosition)) write(field, value);
    field.observed = read(field);
  }
  return true;
}

void ExpandedPanel::observe(Time now, const Send& send) {
  const bool mouseDown = externalView_ && !XPLMGetDatai(externalView_) && xplane::primaryMouseDownInSimulator();
  bool sentAny{};
  for (std::size_t i = 0; i < fields_.size(); ++i) {
    auto& field = fields_[i];
    if (field.sharing != Sharing::Mouse && field.sharing != Sharing::HostPosition) continue;
    if (field.pending && now >= field.expires) field.pending.reset();
    if (mouseDown || mouseWasDown_) {
      const auto current = read(field);
      if (current != kPanelUnavailable && field.observed != kPanelUnavailable && current != field.observed) {
        field.pending = current;
        field.expires = now + 750ms;
        field.sent = false;
      }
      field.observed = current;
    }
    if (field.pending && !field.sent && now >= nextPosition_) {
      field.sent = send({PanelEvent::Position, static_cast<std::uint8_t>(i), *field.pending});
      sentAny |= field.sent;
    }
  }
  if (sentAny) nextPosition_ = now + 90ms;
  mouseWasDown_ = mouseDown;
}

void ExpandedPanel::end(Button& button) {
  if (!button.deadline) return;
  button.deadline.reset();
  XPLMCommandEnd(button.command);
}

void ExpandedPanel::tick(Time now) {
  for (auto& button : commands_) if (button.deadline && now >= *button.deadline) end(button);
}

void ExpandedPanel::resetInputs() {
  for (auto& button : commands_) end(button);
  for (auto& field : fields_) {
    field.pending.reset();
    field.observed = kPanelUnavailable;
  }
  mouseWasDown_ = false;
  nextPosition_ = {};
}
}
