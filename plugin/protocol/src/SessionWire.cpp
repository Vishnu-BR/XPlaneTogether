#include "protocol/SessionWire.hpp"

#include <algorithm>
#include <string_view>

namespace xpt::protocol {
namespace {
bool valid(const PilotIdentity& identity) {
  return !identity.name.empty() && identity.name.size() <= kPilotNameLength &&
         std::all_of(identity.name.begin(), identity.name.end(), [](unsigned char c) { return c >= 32 && c <= 126; }) &&
         !identity.callsign.empty() && identity.callsign.size() <= kCallsignLength &&
         identity.callsign.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") == std::string::npos &&
         identity.simulatorVersion <= 999999;
}
}

std::vector<std::byte> encodePilotIdentity(const PilotIdentity& identity) {
  if (!valid(identity)) return {};
  std::vector<std::byte> payload;
  payload.reserve(7 + identity.name.size() + identity.callsign.size());
  for (int shift : {24, 16, 8, 0})
    payload.push_back(static_cast<std::byte>((identity.simulatorVersion >> shift) & 255u));
  payload.push_back(static_cast<std::byte>((identity.shareTime ? 1 : 0) | (identity.shareWeather ? 2 : 0) |
                                          (identity.nativeFlightPlans ? 4 : 0)));
  payload.push_back(static_cast<std::byte>(identity.name.size()));
  payload.push_back(static_cast<std::byte>(identity.callsign.size()));
  for (char c : identity.name) payload.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  for (char c : identity.callsign) payload.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  return payload;
}

std::optional<PilotIdentity> decodePilotIdentity(std::span<const std::byte> payload) {
  if (payload.size() < 7 || payload[4] > std::byte{7}) return std::nullopt;
  const auto name = std::to_integer<std::size_t>(payload[5]);
  const auto callsign = std::to_integer<std::size_t>(payload[6]);
  if (payload.size() != 7 + name + callsign || name > kPilotNameLength || callsign > kCallsignLength)
    return std::nullopt;
  PilotIdentity identity;
  for (auto byte : payload.first(4))
    identity.simulatorVersion = (identity.simulatorVersion << 8) | std::to_integer<std::uint32_t>(byte);
  identity.shareTime = (payload[4] & std::byte{1}) != std::byte{};
  identity.shareWeather = (payload[4] & std::byte{2}) != std::byte{};
  identity.nativeFlightPlans = (payload[4] & std::byte{4}) != std::byte{};
  identity.name.assign(reinterpret_cast<const char*>(payload.data() + 7), name);
  identity.callsign.assign(reinterpret_cast<const char*>(payload.data() + 7 + name), callsign);
  if (!valid(identity)) return std::nullopt;
  return identity;
}
}
