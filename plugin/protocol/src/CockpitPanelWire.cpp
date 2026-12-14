#include "protocol/CockpitPanelWire.hpp"

#include <algorithm>

namespace xpt::protocol {
namespace {
std::uint16_t readPosition(std::span<const std::byte> bytes) {
  return static_cast<std::uint16_t>((std::to_integer<unsigned>(bytes[0]) << 8) | std::to_integer<unsigned>(bytes[1]));
}
}

namespace {
constexpr int kMinFeet = -2000;
constexpr int kMaxFeet = 60000;
constexpr std::size_t kRouteHeader = 3;
constexpr std::size_t kLegBytes = CockpitRouteLeg{}.ident.size() + 2;
static_assert(kRouteHeader + kCockpitRouteLegs * kLegBytes + sizeof(std::uint32_t) <= 512);
bool validRoute(const CockpitRoute& route, std::size_t size) {
  return route.total <= kCockpitMaxPlanLegs && size <= kCockpitRouteLegs &&
         route.first + size <= route.total &&
         (route.active == kNoActiveRouteLeg || (route.active >= route.first && route.active < route.first + size)) &&
         (route.total == 0 || size > 0);
}
}

std::array<std::byte, 4> encodePanelInput(PanelInput input) {
  return {static_cast<std::byte>(input.event), std::byte{input.control},
          static_cast<std::byte>(input.position >> 8), static_cast<std::byte>(input.position & 255u)};
}

std::optional<PanelInput> decodePanelInput(std::span<const std::byte> body) {
  if (body.size() != 4) return std::nullopt;
  const auto event = static_cast<PanelEvent>(body[0]);
  const auto position = readPosition(body.subspan(2));
  if (event > PanelEvent::Position || (event == PanelEvent::Position ? position == kPanelUnavailable : position != 0))
    return std::nullopt;
  return PanelInput{event, std::to_integer<std::uint8_t>(body[1]), position};
}

std::vector<std::byte> encodePanelState(std::span<const std::uint16_t> state) {
  if (state.size() > kPanelMaxFields) return {};
  std::vector<std::byte> body;
  body.reserve(1 + state.size() * 2);
  body.push_back(static_cast<std::byte>(state.size()));
  for (auto position : state) {
    body.push_back(static_cast<std::byte>(position >> 8));
    body.push_back(static_cast<std::byte>(position & 255u));
  }
  return body;
}

std::optional<PanelState> decodePanelState(std::span<const std::byte> body) {
  if (body.empty()) return std::nullopt;
  const auto count = std::to_integer<std::size_t>(body.front());
  if (count > kPanelMaxFields || body.size() != 1 + 2 * count) return std::nullopt;
  PanelState state;
  state.reserve(count);
  for (std::size_t i = 0; i < count; ++i) state.push_back(readPosition(body.subspan(1 + i * 2, 2)));
  return state;
}

std::vector<std::byte> encodeCockpitRoute(const CockpitRoute& route) {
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

std::optional<CockpitRoute> decodeCockpitRoute(std::span<const std::byte> body) {
  if (body.size() < kRouteHeader || (body.size() - kRouteHeader) % kLegBytes != 0) return std::nullopt;
  CockpitRoute route;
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
