#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>

namespace xpt::protocol {
enum class CockpitVerb : std::uint8_t {
  Invite = 1, Accept, Ready, Commit, Leave, KeepAlive,
  RequestControls, OfferControls, AcceptControls, OwnerHost, OwnerGuest, ReturnControls, DeclineControls, LoadingAircraft
};

struct CockpitSignal {
  CockpitVerb verb{};
  std::uint32_t cockpit{};
  std::uint32_t epoch{};
  std::string airframe;
};

struct CockpitSnapshot {
  AircraftState pose;
  float indicatedAirspeed{};
  float trueAirspeed{};
  float verticalSpeedFpm{};
  float parkingBrake{};
  float flapHandle{};
  float mixture{};
  std::uint32_t switches{};
  std::array<std::uint32_t, 5> radios{};  // COM1, COM2, NAV1, NAV2 and transponder code.
};

struct CockpitSystems {
  std::array<std::uint32_t, 4> standbyRadios{};  // COM1, COM2, NAV1 and NAV2.
  float headingBugDeg{};
  float altitudeTargetFt{};
  float verticalSpeedTargetFpm{};
  float barometerInHg{29.92F};
  float speedbrakeHandle{};
  std::uint32_t switches{};  // Generator 1, pitot heat (pilot).
  std::uint32_t fuelSelector{};
  std::uint32_t transponderMode{};
};

struct B738PanelSnapshot {
  float selectedSpeed{};
  float speedbrakeLever{};
  std::array<float, 4> landingLights{};
  int positionLights{};
  int taxiLights{};
  int transponderSelector{};
  bool mach{};
  bool parkingValve{};
};

// All shared-cockpit payloads begin with their invitation ID.
std::uint32_t cockpitId(std::span<const std::byte> payload);
Packet cockpitPacket(MessageKind kind, std::uint32_t id, std::uint32_t epoch, std::span<const std::byte> body);
Packet encodeCockpitSignal(const CockpitSignal& signal);
std::optional<CockpitSignal> decodeCockpitSignal(const Packet& packet);
std::optional<CockpitCommand> decodeCockpitCommand(std::span<const std::byte> body);
std::vector<std::byte> encodeCockpitSnapshot(const CockpitSnapshot& snapshot);
std::optional<CockpitSnapshot> decodeCockpitSnapshot(std::span<const std::byte> body);
std::vector<std::byte> encodeCockpitSystems(const CockpitSystems& systems);
std::optional<CockpitSystems> decodeCockpitSystems(std::span<const std::byte> body);
std::vector<std::byte> encodeB738Panel(const B738PanelSnapshot& panel);
std::optional<B738PanelSnapshot> decodeB738Panel(std::span<const std::byte> body);
}
