#include "protocol/CockpitWire.hpp"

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
  if (verb < CockpitVerb::Invite || verb > CockpitVerb::DeclineControls) return std::nullopt;
  std::string airframe;
  if (verb == CockpitVerb::Invite) {
    for (auto byte : std::span<const std::byte>(packet.payload).subspan(5)) {
      const auto value = std::to_integer<unsigned char>(byte);
      if (value < 32 || value > 126) return std::nullopt;
      airframe.push_back(static_cast<char>(value));
    }
    if (!airframe.starts_with("Aircraft/Laminar Research/") || !airframe.ends_with(".acf") ||
        airframe.find("..") != std::string::npos || airframe.find_first_of("\\:") != std::string::npos)
      return std::nullopt;
  } else if (packet.payload.size() != 5) return std::nullopt;
  return CockpitSignal{verb, cockpitId(packet.payload), packet.ownershipEpoch, std::move(airframe)};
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
  for (auto radio : snapshot.radios) put(result, radio);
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
  const auto within = [](auto v, auto low, auto high) { return v == 0 || (v >= low && v <= high); };
  if (!within(snapshot.radios[0], 118000u, 136990u) || !within(snapshot.radios[1], 118000u, 136990u) ||
      !within(snapshot.radios[2], 10800u, 11795u) || !within(snapshot.radios[3], 10800u, 11795u) ||
      snapshot.radios[4] > 7777u) return std::nullopt;
  for (auto transponder = snapshot.radios[4]; transponder; transponder /= 10)
    if (transponder % 10 > 7) return std::nullopt;
  if (!(snapshot.indicatedAirspeed >= 0.0F && snapshot.indicatedAirspeed <= 2000.0F) ||
      !(snapshot.trueAirspeed >= 0.0F && snapshot.trueAirspeed <= 1500.0F) ||
      !(std::abs(snapshot.verticalSpeedFpm) <= 100000.0F) ||
      !ratio(snapshot.parkingBrake) || !ratio(snapshot.flapHandle) || !ratio(snapshot.mixture)) return std::nullopt;
  return snapshot;
}
}
