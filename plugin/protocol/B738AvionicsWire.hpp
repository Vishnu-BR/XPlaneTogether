#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace xpt::protocol {
enum class B738Switch : std::uint8_t {
  StandbyBattery, BusTransfer, Generator1, Generator2, ApuGenerator, ApuGenLeft, ApuGenRight, GroundPower, ApuSelector,
  CabinUtility, PassengerPower,
  FuelPumpLeft, FuelPumpCenter, FuelPumpRight, Crossfeed,
  EngineHydraulicLeft, EngineHydraulicRight, ElectricHydraulicLeft, ElectricHydraulicRight,
  EngineBleedLeft, EngineBleedRight, ApuBleed, PackLeft, PackRight, IsolationValve, RecircLeft, RecircRight,
  WingHeat, EngineHeatLeft, EngineHeatRight, CaptainProbes, FirstOfficerProbes,
  WindowHeat1, WindowHeat2, WindowHeat3, WindowHeat4, YawDamper,
  Count
};
inline constexpr std::size_t kB738SwitchCount = static_cast<std::size_t>(B738Switch::Count);
inline constexpr std::uint8_t kB738MissingSwitch = 255;

enum class B738Button : std::uint8_t {
  StandbyBatteryOn, StandbyBatteryOff, BusTransferOn, BusTransferOff,
  Generator1On, Generator1Off, Generator2On, Generator2Off, ApuGenLeftOn, ApuGenLeftOff,
  ApuGenRightOn, ApuGenRightOff, GroundPowerOn, GroundPowerOff, ApuUp, ApuDown,
  CabinUtilityOn, CabinUtilityOff, PassengerPowerOn, PassengerPowerOff,
  CrossfeedOn, CrossfeedOff,
  EngineHydraulicLeftOn, EngineHydraulicLeftOff, EngineHydraulicRightOn, EngineHydraulicRightOff,
  ElectricHydraulicLeftOn, ElectricHydraulicLeftOff, ElectricHydraulicRightOn, ElectricHydraulicRightOff,
  EngineBleedLeftOn, EngineBleedLeftOff, EngineBleedRightOn, EngineBleedRightOff, ApuBleedOn, ApuBleedOff,
  PackLeftUp, PackLeftDown, PackRightUp, PackRightDown, IsolationUp, IsolationDown, BleedReset,
  RecircLeftOn, RecircLeftOff, RecircRightOn, RecircRightOff,
  WingHeatOn, WingHeatOff, EngineHeatLeftOn, EngineHeatLeftOff, EngineHeatRightOn, EngineHeatRightOff,
  CaptainProbesOn, CaptainProbesOff, FirstOfficerProbesOn, FirstOfficerProbesOff,
  WindowHeat1On, WindowHeat1Off, WindowHeat2On, WindowHeat2Off, WindowHeat3On, WindowHeat3Off,
  WindowHeat4On, WindowHeat4Off, YawDamperOn, YawDamperOff,
  CaptainFlightDirector, FirstOfficerFlightDirector, AutothrottleArm, AutothrottleOff,
  N1, Speed, LevelChange, HeadingSelect, Approach, VorLoc, Lnav, AltitudeHold, VerticalSpeed, Vnav,
  CmdA, CmdB, CwsA, CwsB, AutopilotDisconnect, CaptainAutothrottleDisconnect, FirstOfficerAutothrottleDisconnect,
  SpeedIntervene, AltitudeIntervene, CaptainToga, FirstOfficerToga,
  Count
};

enum class B738InputKind : std::uint8_t { Button = 1, ReleaseApu, FuelPump, CduKey };
struct B738SystemsInput {
  B738InputKind kind{};
  std::uint8_t index{};
  std::uint8_t value{};
};

inline constexpr auto kB738CduKeys = std::to_array<std::string_view>({
    "key_A", "key_B", "key_C", "key_D", "key_E", "key_F", "key_G", "key_H", "key_I", "key_J",
    "key_K", "key_L", "key_M", "key_N", "key_O", "key_P", "key_Q", "key_R", "key_S", "key_T",
    "key_U", "key_V", "key_W", "key_X", "key_Y", "key_Z",
    "key_0", "key_1", "key_2", "key_3", "key_4", "key_5", "key_6", "key_7", "key_8", "key_9",
    "key_period", "key_minus", "key_space", "key_delete", "key_slash", "key_clear",
    "ls_1l", "ls_2l", "ls_3l", "ls_4l", "ls_5l", "ls_6l", "ls_1r", "ls_2r", "ls_3r", "ls_4r", "ls_5r", "ls_6r",
    "index", "fpln", "clb", "crz", "des", "prog", "exec", "hold", "dep_arr", "legs", "dir_intc", "fix",
    "navrad", "prev", "next"
});

inline constexpr std::array<std::string_view, 17> kB738McpLabels{
    "N1", "SPEED", "LVL CHG", "VNAV", "LNAV", "VOR/LOC", "APP", "HDG SEL", "ALT HLD", "V/S",
    "CMD A", "CMD B", "CWS A", "CWS B", "A/T", "CAPT F/D", "F/O F/D"
};

struct B738OverheadSnapshot {
  std::array<std::uint8_t, kB738SwitchCount> switches;
  std::uint32_t mcpLights{};

  B738OverheadSnapshot() { switches.fill(kB738MissingSwitch); }
};

inline constexpr std::size_t kB738CduRows = 16;
inline constexpr std::size_t kB738CduColumns = 24;
struct B738CduScreen {
  std::array<std::array<char, kB738CduColumns>, kB738CduRows> rows{};
  bool execute{};
};

struct B738FmcView {
  std::array<std::optional<B738CduScreen>, 2> screens;
  std::optional<std::uint32_t> mcpLights;
};

[[nodiscard]] std::uint8_t b738SwitchMaximum(B738Switch control);
[[nodiscard]] std::array<std::byte, 3> encodeB738SystemsInput(const B738SystemsInput& input);
[[nodiscard]] std::optional<B738SystemsInput> decodeB738SystemsInput(std::span<const std::byte> payload);
[[nodiscard]] std::vector<std::byte> encodeB738Overhead(const B738OverheadSnapshot& state);
[[nodiscard]] std::optional<B738OverheadSnapshot> decodeB738Overhead(std::span<const std::byte> payload);
[[nodiscard]] std::vector<std::byte> encodeB738Cdu(const B738CduScreen& screen);
[[nodiscard]] std::optional<B738CduScreen> decodeB738Cdu(std::span<const std::byte> payload);
}
