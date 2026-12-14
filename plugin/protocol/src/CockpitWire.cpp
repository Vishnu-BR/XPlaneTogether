#include "protocol/CockpitWire.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace xpt::protocol {
namespace {
void put(std::vector<std::byte>& bytes, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(static_cast<std::byte>((value >> shift) & 0xFF));
}
std::uint32_t get(std::span<const std::byte> bytes) {
  std::uint32_t value{};
  for (auto byte : bytes.first(4)) value = (value << 8) | std::to_integer<std::uint32_t>(byte);
  return value;
}
bool ratio(float value) { return value >= 0.0F && value <= 1.0F; }
bool radioFrequency(std::uint32_t value, bool com) {
  return value == 0 || (com ? value >= 118000u && value <= 136990u : value >= 10800u && value <= 11795u);
}

std::optional<B738LeverPositions> leverPositions(std::span<const std::byte> body) {
  if (body.size() != 12) return std::nullopt;
  const auto flaps = get(body);
  const auto gear = get(body.subspan(4));
  const auto speedbrake = get(body.subspan(8));
  if (flaps > 8 || gear > static_cast<std::uint32_t>(B738Gear::Down) || speedbrake > 1000)
    return std::nullopt;
  return B738LeverPositions{{static_cast<std::uint16_t>(flaps), static_cast<std::uint16_t>(gear),
                            static_cast<std::uint16_t>(speedbrake)}};
}
}

std::uint32_t cockpitId(std::span<const std::byte> payload) {
  return payload.size() >= 4 ? get(payload) : 0;
}

Packet cockpitPacket(MessageKind kind, std::uint32_t id, std::uint32_t epoch,
                     std::span<const std::byte> body) {
  Packet packet;
  packet.kind = kind;
  packet.ownershipEpoch = epoch;
  put(packet.payload, id);
  packet.payload.insert(packet.payload.end(), body.begin(), body.end());
  return packet;
}

Packet encodeCockpitSignal(const CockpitSignal& signal) {
  std::vector<std::byte> body{static_cast<std::byte>(signal.verb)};
  for (const char byte : signal.airframe) body.push_back(static_cast<std::byte>(static_cast<unsigned char>(byte)));
  return cockpitPacket(MessageKind::SessionControl, signal.cockpit, signal.epoch, body);
}

std::optional<CockpitSignal> decodeCockpitSignal(const Packet& packet) {
  if (packet.kind != MessageKind::SessionControl || packet.payload.size() < 5 ||
      packet.payload.size() > 165 || cockpitId(packet.payload) == 0) return std::nullopt;
  const auto verb = static_cast<CockpitVerb>(packet.payload[4]);
  if (verb < CockpitVerb::Invite || verb > CockpitVerb::RequestJoin) return std::nullopt;
  std::string airframe;
  if (verb == CockpitVerb::Invite || verb == CockpitVerb::InviteAirborne) {
    for (auto byte : std::span<const std::byte>(packet.payload).subspan(5)) {
      const auto value = std::to_integer<unsigned char>(byte);
      if (value < 32 || value > 126) return std::nullopt;
      airframe.push_back(static_cast<char>(value));
    }
    if (!aircraft::isStockAirframe(airframe)) return std::nullopt;
  } else if (packet.payload.size() != 5) return std::nullopt;
  return CockpitSignal{verb, cockpitId(packet.payload), packet.ownershipEpoch, std::move(airframe)};
}

std::optional<CockpitCommand> decodeCockpitCommand(std::span<const std::byte> body) {
  if (body.size() != 1) return std::nullopt;
  const auto command = static_cast<CockpitCommand>(std::to_integer<unsigned>(body.front()));
  if (!validCommand(command)) return std::nullopt;
  return command;
}

std::vector<std::byte> encodeCockpitSnapshot(const CockpitSnapshot& snapshot) {
  auto pose = encodeAircraftState(snapshot.pose);
  if (pose.empty()) return {};
  std::vector<std::byte> result;
  result.reserve(48 + pose.size());
  for (float value : {snapshot.indicatedAirspeed, snapshot.trueAirspeed, snapshot.verticalSpeedFpm,
                      snapshot.parkingBrake, snapshot.flapHandle, snapshot.mixture}) {
    put(result, std::bit_cast<std::uint32_t>(value));
  }
  put(result, snapshot.switches);
  for (std::size_t i = 0; i < snapshot.radios.size(); ++i) {
    const auto frequency = snapshot.radios[i];
    put(result, i == 4 || radioFrequency(frequency, i < 2) ? frequency : 0);
  }
  result.insert(result.end(), pose.begin(), pose.end());
  return result;
}

std::optional<CockpitSnapshot> decodeCockpitSnapshot(std::span<const std::byte> body) {
  if (body.size() <= 48) return std::nullopt;
  auto pose = decodeAircraftState(body.subspan(48));
  if (!pose) return std::nullopt;
  const auto value = [body](std::size_t offset) { return std::bit_cast<float>(get(body.subspan(offset))); };
  CockpitSnapshot snapshot{std::move(*pose), value(0), value(4), value(8), value(12), value(16), value(20),
                           get(body.subspan(24))};
  for (std::size_t i = 0; i < snapshot.radios.size(); ++i) snapshot.radios[i] = get(body.subspan(28 + i * 4));
  for (std::size_t i = 0; i < 4; ++i)
    if (!radioFrequency(snapshot.radios[i], i < 2)) return std::nullopt;
  if (snapshot.radios[4] > 7777u) return std::nullopt;
  for (auto transponder = snapshot.radios[4]; transponder; transponder /= 10)
    if (transponder % 10 > 7) return std::nullopt;
  if (!(snapshot.indicatedAirspeed >= 0.0F && snapshot.indicatedAirspeed <= 2000.0F) ||
      !(snapshot.trueAirspeed >= 0.0F && snapshot.trueAirspeed <= 1500.0F) ||
      !(std::abs(snapshot.verticalSpeedFpm) <= 100000.0F) ||
      !ratio(snapshot.parkingBrake) || !ratio(snapshot.flapHandle) || !ratio(snapshot.mixture)) return std::nullopt;
  return snapshot;
}

std::vector<std::byte> encodeCockpitSystems(const CockpitSystems& systems) {
  std::vector<std::byte> body;
  body.reserve(48);
  for (std::size_t i = 0; i < systems.standbyRadios.size(); ++i) {
    const auto frequency = systems.standbyRadios[i];
    put(body, radioFrequency(frequency, i < 2) ? frequency : 0);
  }
  for (float value : {systems.headingBugDeg, systems.altitudeTargetFt, systems.verticalSpeedTargetFpm,
                      systems.barometerInHg, systems.speedbrakeHandle}) {
    put(body, std::bit_cast<std::uint32_t>(value));
  }
  for (auto value : {systems.switches, systems.fuelSelector, systems.transponderMode}) put(body, value);
  return body;
}

std::optional<CockpitSystems> decodeCockpitSystems(std::span<const std::byte> body) {
  if (body.size() != 48) return std::nullopt;
  CockpitSystems systems;
  for (std::size_t i = 0; i < systems.standbyRadios.size(); ++i) {
    const auto frequency = get(body.subspan(i * 4));
    if (!radioFrequency(frequency, i < 2)) return std::nullopt;
    systems.standbyRadios[i] = frequency;
  }
  const auto value = [body](std::size_t offset) { return std::bit_cast<float>(get(body.subspan(offset))); };
  systems.headingBugDeg = value(16);
  systems.altitudeTargetFt = value(20);
  systems.verticalSpeedTargetFpm = value(24);
  systems.barometerInHg = value(28);
  systems.speedbrakeHandle = value(32);
  systems.switches = get(body.subspan(36));
  systems.fuelSelector = get(body.subspan(40));
  systems.transponderMode = get(body.subspan(44));
  if (!(systems.headingBugDeg >= 0.0F && systems.headingBugDeg <= 360.0F) ||
      !(systems.altitudeTargetFt >= -2000.0F && systems.altitudeTargetFt <= 100000.0F) ||
      !(std::abs(systems.verticalSpeedTargetFpm) <= 20000.0F) ||
      !(systems.barometerInHg >= 20.0F && systems.barometerInHg <= 35.0F) ||
      !(systems.speedbrakeHandle >= -0.5F && systems.speedbrakeHandle <= 1.0F) ||
      systems.switches > 3 || systems.fuelSelector > 5 || systems.transponderMode > 7) return std::nullopt;
  return systems;
}

std::vector<std::byte> encodeB738Panel(const B738PanelSnapshot& panel) {
  std::vector<std::byte> body;
  body.reserve(40);
  put(body, std::bit_cast<std::uint32_t>(panel.selectedSpeed));
  put(body, std::bit_cast<std::uint32_t>(panel.speedbrakeLever));
  for (float light : panel.landingLights) put(body, std::bit_cast<std::uint32_t>(light));
  put(body, static_cast<std::uint32_t>(panel.positionLights) + 1u);
  put(body, static_cast<std::uint32_t>(panel.taxiLights));
  put(body, static_cast<std::uint32_t>(panel.transponderSelector));
  put(body, (panel.mach ? 1u : 0u) | (panel.parkingValve ? 2u : 0u));
  return body;
}

std::optional<B738PanelSnapshot> decodeB738Panel(std::span<const std::byte> body) {
  if (body.size() != 40) return std::nullopt;
  const auto position = get(body.subspan(24));
  const auto taxi = get(body.subspan(28));
  const auto transponder = get(body.subspan(32));
  const auto flags = get(body.subspan(36));
  if (position > 2 || taxi > 2 || transponder > 5 || flags > 3) return std::nullopt;

  const auto value = [body](std::size_t offset) { return std::bit_cast<float>(get(body.subspan(offset))); };
  B738PanelSnapshot panel;
  panel.selectedSpeed = value(0);
  panel.speedbrakeLever = value(4);
  panel.mach = (flags & 1u) != 0;
  panel.parkingValve = (flags & 2u) != 0;
  if (!(panel.selectedSpeed >= 0.0F && panel.selectedSpeed <= (panel.mach ? 2.0F : 999.0F)) ||
      !ratio(panel.speedbrakeLever)) return std::nullopt;
  for (std::size_t i = 0; i < panel.landingLights.size(); ++i) {
    panel.landingLights[i] = value(8 + 4 * i);
    if (!ratio(panel.landingLights[i])) return std::nullopt;
  }
  panel.positionLights = static_cast<int>(position) - 1;
  panel.taxiLights = static_cast<int>(taxi);
  panel.transponderSelector = static_cast<int>(transponder);
  return panel;
}

std::vector<std::byte> encodeB738LeverInput(const B738LeverInput& input) {
  std::vector<std::byte> body;
  body.reserve(20);
  put(body, input.request);
  put(body, input.changed);
  for (const auto value : input.positions.values) put(body, value);
  return body;
}

std::optional<B738LeverInput> decodeB738LeverInput(std::span<const std::byte> body) {
  if (body.size() != 20) return std::nullopt;
  const auto request = get(body);
  const auto changed = get(body.subspan(4));
  const auto positions = leverPositions(body.subspan(8));
  if (request == 0 || changed == 0 || changed > kB738AllLevers || !positions) return std::nullopt;
  return B738LeverInput{*positions, request, static_cast<std::uint8_t>(changed)};
}

std::vector<std::byte> encodeB738LeverState(const B738LeverState& state) {
  std::vector<std::byte> body;
  body.reserve(16);
  put(body, state.processedRequest);
  for (const auto value : state.positions.values) put(body, value);
  return body;
}

std::optional<B738LeverState> decodeB738LeverState(std::span<const std::byte> body) {
  if (body.size() != 16) return std::nullopt;
  const auto positions = leverPositions(body.subspan(4));
  if (!positions) return std::nullopt;
  return B738LeverState{*positions, get(body)};
}
}
