#include "protocol/Sf50Wire.hpp"

namespace xpt::protocol {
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

}
