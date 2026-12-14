#include "protocol/Sf50Wire.hpp"

#include <algorithm>

namespace xpt::protocol {
namespace {
constexpr int kMinFeet = -2000;
constexpr int kMaxFeet = 60000;
constexpr std::size_t kRouteHeader = 3;
constexpr std::size_t kLegBytes = Sf50RouteLeg{}.ident.size() + 2;
static_assert(kRouteHeader + kSf50RouteLegs * kLegBytes + sizeof(std::uint32_t) <= 512);
bool validRoute(const Sf50Route& route, std::size_t size) {
  return route.total <= kSf50MaxPlanLegs && size <= kSf50RouteLegs &&
         route.first + size <= route.total &&
         (route.active == kSf50Unavailable || (route.active >= route.first && route.active < route.first + size)) &&
         (route.total == 0 || size > 0);
}
}

std::array<std::byte, 2> encodeSf50Input(Sf50Input input) {
  return {std::byte{input.panel}, std::byte{input.action}};
}

std::optional<Sf50Input> decodeSf50Input(std::span<const std::byte> body) {
  if (body.size() != 2) return std::nullopt;
  const auto panel = std::to_integer<std::uint8_t>(body[0]);
  const auto action = std::to_integer<std::uint8_t>(body[1]);
  if (panel > 2 || action >= (panel == 0 ? static_cast<std::size_t>(Sf50Panel::Count) : kSf50GpsKeys.size()))
    return std::nullopt;
  return Sf50Input{panel, action};
}

std::vector<std::byte> encodeSf50Systems(const Sf50Systems& systems) {
  std::vector<std::byte> body;
  body.reserve(kSf50SwitchCount + 3);
  for (auto position : systems.positions) body.push_back(std::byte{position});
  for (unsigned shift : {16u, 8u, 0u}) body.push_back(static_cast<std::byte>((systems.modes >> shift) & 255u));
  return body;
}

std::optional<Sf50Systems> decodeSf50Systems(std::span<const std::byte> body) {
  if (body.size() != kSf50SwitchCount + 3) return std::nullopt;
  Sf50Systems systems;
  for (std::size_t i = 0; i < kSf50SwitchCount; ++i) {
    const auto position = std::to_integer<std::uint8_t>(body[i]);
    const auto control = static_cast<Sf50Switch>(i);
    const auto maximum = control == Sf50Switch::Fan || control == Sf50Switch::OxygenMaster ? 2 : 1;
    if (position != kSf50Unavailable && position > maximum) return std::nullopt;
    systems.positions[i] = position;
  }
  for (const auto byte : body.last(3)) systems.modes = (systems.modes << 8) | std::to_integer<std::uint32_t>(byte);
  if (systems.modes >= (1u << (2 * kSf50ApLabels.size()))) return std::nullopt;
  for (std::size_t i = 0; i < kSf50ApLabels.size(); ++i)
    if (((systems.modes >> (2 * i)) & 3u) == 3) return std::nullopt;
  return systems;
}

std::vector<std::byte> encodeSf50Route(const Sf50Route& route) {
  if (!validRoute(route, route.legs.size())) return {};
  std::vector<std::byte> body{std::byte{route.first}, std::byte{route.total}, std::byte{route.active}};
  body.reserve(kRouteHeader + route.legs.size() * kLegBytes);
  for (const auto& leg : route.legs) {
    for (const char cell : leg.ident) {
      const auto byte = static_cast<unsigned char>(cell);
      body.push_back(static_cast<std::byte>(byte >= 32 && byte <= 126 ? byte : ' '));
    }
    const auto altitude = static_cast<unsigned>(std::clamp(leg.feet, kMinFeet, kMaxFeet) - kMinFeet);
    body.push_back(static_cast<std::byte>(altitude >> 8));
    body.push_back(static_cast<std::byte>(altitude & 255u));
  }
  return body;
}

std::optional<Sf50Route> decodeSf50Route(std::span<const std::byte> body) {
  if (body.size() < kRouteHeader || (body.size() - kRouteHeader) % kLegBytes != 0) return std::nullopt;
  Sf50Route route;
  route.first = std::to_integer<std::uint8_t>(body[0]);
  route.total = std::to_integer<std::uint8_t>(body[1]);
  route.active = std::to_integer<std::uint8_t>(body[2]);
  const auto count = (body.size() - kRouteHeader) / kLegBytes;
  if (!validRoute(route, count)) return std::nullopt;
  route.legs.resize(count);
  std::size_t offset = kRouteHeader;
  for (auto& leg : route.legs) {
    for (auto& cell : leg.ident) {
      const auto byte = std::to_integer<unsigned char>(body[offset++]);
      if (byte < 32 || byte > 126) return std::nullopt;
      cell = static_cast<char>(byte);
    }
    const auto highByte = std::to_integer<int>(body[offset++]);
    leg.feet = kMinFeet + (highByte << 8) + std::to_integer<int>(body[offset++]);
    if (leg.feet > kMaxFeet) return std::nullopt;
  }
  return route;
}
}
