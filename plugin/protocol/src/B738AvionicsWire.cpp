#include "protocol/B738AvionicsWire.hpp"

namespace xpt::protocol {
std::uint8_t b738SwitchMaximum(B738Switch control) {
  switch (control) {
    case B738Switch::ApuSelector:
    case B738Switch::PackLeft:
    case B738Switch::PackRight:
    case B738Switch::IsolationValve:
      return 2;
    default:
      return 1;
  }
}

std::array<std::byte, 3> encodeB738SystemsInput(const B738SystemsInput& input) {
  return {static_cast<std::byte>(input.kind), std::byte{input.index}, std::byte{input.value}};
}

std::optional<B738SystemsInput> decodeB738SystemsInput(std::span<const std::byte> payload) {
  if (payload.size() != 3) return std::nullopt;
  const auto kind = static_cast<B738InputKind>(payload[0]);
  const auto index = std::to_integer<std::uint8_t>(payload[1]);
  const auto value = std::to_integer<std::uint8_t>(payload[2]);
  switch (kind) {
    case B738InputKind::Button:
      if (index >= static_cast<std::uint8_t>(B738Button::Count) || value != 0) return std::nullopt;
      break;
    case B738InputKind::ReleaseApu:
      if (index != 0 || value != 0) return std::nullopt;
      break;
    case B738InputKind::FuelPump:
      if (index > 2 || value > 1) return std::nullopt;
      break;
    case B738InputKind::CduKey:
      if (index >= kB738CduKeys.size() || value > 1) return std::nullopt;
      break;
    default:
      return std::nullopt;
  }
  return B738SystemsInput{kind, index, value};
}

std::vector<std::byte> encodeB738Overhead(const B738OverheadSnapshot& state) {
  std::vector<std::byte> payload;
  payload.reserve(kB738SwitchCount + 3);
  for (auto position : state.switches) payload.push_back(std::byte{position});
  for (unsigned bit : {16u, 8u, 0u}) payload.push_back(static_cast<std::byte>((state.mcpLights >> bit) & 0xffu));
  return payload;
}

std::optional<B738OverheadSnapshot> decodeB738Overhead(std::span<const std::byte> payload) {
  if (payload.size() != kB738SwitchCount + 3) return std::nullopt;
  B738OverheadSnapshot state;
  for (std::size_t i = 0; i < kB738SwitchCount; ++i) {
    const auto value = std::to_integer<std::uint8_t>(payload[i]);
    if (value != kB738MissingSwitch && value > b738SwitchMaximum(static_cast<B738Switch>(i))) return std::nullopt;
    state.switches[i] = value;
  }
  for (const auto byte : payload.last(3))
    state.mcpLights = (state.mcpLights << 8) | std::to_integer<std::uint32_t>(byte);
  if (state.mcpLights >= (1u << kB738McpLabels.size())) return std::nullopt;
  return state;
}

std::vector<std::byte> encodeB738Cdu(const B738CduScreen& screen) {
  std::vector<std::byte> payload;
  payload.reserve(1 + kB738CduRows * kB738CduColumns);
  payload.push_back(screen.execute ? std::byte{1} : std::byte{0});
  for (const auto& row : screen.rows) {
    for (const char cell : row) payload.push_back(static_cast<std::byte>(static_cast<unsigned char>(cell)));
  }
  return payload;
}

std::optional<B738CduScreen> decodeB738Cdu(std::span<const std::byte> payload) {
  if (payload.size() != 1 + kB738CduRows * kB738CduColumns || payload.front() > std::byte{1})
    return std::nullopt;
  B738CduScreen screen;
  screen.execute = payload.front() == std::byte{1};
  std::size_t index = 1;
  for (auto& row : screen.rows) {
    for (auto& cell : row) {
      const auto byte = std::to_integer<unsigned char>(payload[index++]);
      if (byte < 32 || byte > 126) return std::nullopt;
      cell = static_cast<char>(byte);
    }
  }
  return screen;
}
}
