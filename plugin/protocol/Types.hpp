#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace xpt::protocol {

constexpr std::uint16_t kProtocolVersion = 1;
constexpr std::uint32_t kMagic = 0x58505431u;  // XPT1
constexpr std::size_t kMaxPayloadBytes = 64 * 1024;

enum class MessageKind : std::uint8_t {
  Hello = 1,
  AircraftState = 2,
  FlightControls = 3,
  CockpitCommand = 4,
  StateSnapshot = 5,
  SessionControl = 6,
  Ping = 7,
  Pong = 8,
  SystemsSnapshot = 9,
  B738PanelSnapshot = 10,
  B738LeverRequest = 11,
  B738LeverSnapshot = 12,
  B738SystemsInput = 13,
  B738OverheadSnapshot = 14,
  B738Cdu1Snapshot = 15,
  B738Cdu2Snapshot = 16,
  Sf50Input = 17,
  Sf50SystemsSnapshot = 18,
  Sf50RouteSnapshot = 19,
  PanelInput = 20,
  PanelSnapshot = 21,
  SharedRouteSnapshot = 22,
  SecondaryRouteSnapshot = 23,
  Goodbye = 24,
  AircraftAnimation = 25,
  EnvironmentSnapshot = 26,
  NativePlanPrimary = 27,
  NativePlanSecondary = 28,
  ResumeSeparate = 29,
};

struct Packet {
  MessageKind kind{MessageKind::Hello};
  std::uint8_t flags{0};
  std::uint32_t sequence{0};
  std::uint32_t ownershipEpoch{0};
  std::uint64_t monotonicNanos{0};
  std::vector<std::byte> payload;
};

struct AircraftAnimation {
  float slats{}, reversers{}, noseWheelDeg{}, wheelRadPerSec{}, noseDeflectionM{}, mainDeflectionM{}, propRadPerSec{};
  std::array<float, 3> yoke{};
  std::array<float, 4> engineRadPerSec{};
};

struct AircraftState {
  double latitudeDeg{0.0};
  double longitudeDeg{0.0};
  double altitudeMslM{0.0};
  float pitchDeg{0.0F};
  float rollDeg{0.0F};
  float headingDeg{0.0F};
  std::array<float, 3> linearVelocityMps{};  // East, up, north.
  std::array<float, 3> angularVelocityRadps{};
  float gearRatio{0.0F};
  float flapRatio{0.0F};
  float spoilerRatio{0.0F};
  float throttleRatio{0.0F};
  std::uint32_t lightBits{0};
  std::uint32_t engineBits{0};
  bool onGround{false};
  std::string icaoType;
  std::string livery;
  std::optional<AircraftAnimation> animation;
};

struct FlightControls {
  float pitch{-0.0F};
  float roll{0.0F};
  float yaw{0.0F};
  std::array<float, 8> throttles{};
  std::array<float, 8> mixtures{};
  std::array<float, 8> propellers{};
  float leftBrake{0.0F};
  float rightBrake{0.0F};
  float pitchTrim{0.0F};
  float rollTrim{0.0F};
  float yawTrim{0.0F};
  float collective{0.0F};
};

enum class CockpitCommand : std::uint16_t {
  GearToggle = 1,
  FlapsUp,
  FlapsDown,
  SpeedbrakeToggle,
  ParkingBrakeToggle,
  AutopilotDisconnect,
  HeadingSync,
  AltitudeSync,
  StarterEngage1,
  StarterEngage2,
  BatteryToggle,
  BeaconToggle,
  StrobeToggle,
  LandingLightsToggle,
  TaxiLightsToggle,
  GeneratorToggle,
  PitotHeatToggle,
  Com1Swap,
  Com2Swap,
  Nav1Swap,
  Nav2Swap,
  HeadingDown,
  HeadingUp,
  AltitudeDown,
  AltitudeUp,
  BarometerDown,
  BarometerUp,
  Com1CoarseDown833,
  Com1CoarseUp833,
  Com1FineDown833,
  Com1FineUp833,
  Com2CoarseDown833,
  Com2CoarseUp833,
  Com2FineDown833,
  Com2FineUp833,
  Com1CoarseDown,
  Com1CoarseUp,
  Com1FineDown,
  Com1FineUp,
  Com2CoarseDown,
  Com2CoarseUp,
  Com2FineDown,
  Com2FineUp,
  Nav1CoarseDown,
  Nav1CoarseUp,
  Nav1FineDown,
  Nav1FineUp,
  Nav2CoarseDown,
  Nav2CoarseUp,
  Nav2FineDown,
  Nav2FineUp,
  TransponderOff,
  TransponderStandby,
  TransponderOn,
  TransponderAltitude,
  TransponderTest,
  TransponderIdent,
  TransponderClear,
  TransponderDigit0,
  TransponderDigit1,
  TransponderDigit2,
  TransponderDigit3,
  TransponderDigit4,
  TransponderDigit5,
  TransponderDigit6,
  TransponderDigit7,
  B738PositionLightsUp,
  B738PositionLightsDown,
  B738TaxiLightsUp,
  B738TaxiLightsDown,
  B738LandingLightsAll,
  B738ParkingBrake,
  B738SpeedbrakeExtend,
  B738SpeedbrakeRetract,
  B738McpSpeedUp,
  B738McpSpeedDown,
  B738McpVerticalSpeedUp,
  B738McpVerticalSpeedDown,
  B738McpSpeedUnits,
  B738TransponderUp,
  B738TransponderDown,
  B738TransponderIdent,
  B738TransponderThousandsUp,
  B738TransponderThousandsDown,
  B738TransponderHundredsUp,
  B738TransponderHundredsDown,
  B738TransponderTensUp,
  B738TransponderTensDown,
  B738TransponderOnesUp,
  B738TransponderOnesDown,
  Battery1On,
  Battery1Off,
  AvionicsOn,
  AvionicsOff,
};

}
