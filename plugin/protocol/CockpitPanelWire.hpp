#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>

namespace xpt::protocol {
enum class PanelEvent : std::uint8_t { Press, Release, Position };
struct PanelInput {
  PanelEvent event{};
  std::uint8_t control{};
  std::uint16_t position{};
};
inline constexpr std::uint16_t kPanelUnavailable = 0xffff;
inline constexpr std::size_t kPanelMaxFields = 100;
using PanelState = std::vector<std::uint16_t>;

[[nodiscard]] std::array<std::byte, 4> encodePanelInput(PanelInput input);
[[nodiscard]] std::optional<PanelInput> decodePanelInput(std::span<const std::byte> body);
[[nodiscard]] std::vector<std::byte> encodePanelState(std::span<const std::uint16_t> state);
[[nodiscard]] std::optional<PanelState> decodePanelState(std::span<const std::byte> body);

inline constexpr std::uint8_t kNoActiveRouteLeg = 255;
inline constexpr std::size_t kCockpitRouteLegs = 44;
inline constexpr std::size_t kCockpitMaxPlanLegs = 100;
struct CockpitRouteLeg {
  std::array<char, 8> ident{};
  int feet{};
};
struct CockpitRoute {
  std::uint8_t first{};
  std::uint8_t total{};
  std::uint8_t active{kNoActiveRouteLeg};
  std::vector<CockpitRouteLeg> legs;
};

[[nodiscard]] std::vector<std::byte> encodeCockpitRoute(const CockpitRoute& route);
[[nodiscard]] std::optional<CockpitRoute> decodeCockpitRoute(std::span<const std::byte> body);
}
