#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>

namespace xpt::protocol {
inline constexpr std::size_t kMaxFlightPlanBytes = 8192;
inline constexpr std::uint8_t kFlightPlanNoDestination = 255;
inline constexpr std::size_t kFlightPlanIdentLength = 32;
inline constexpr std::size_t kMaxNativePlanPayload = 4 + 10 + kFlightPlanIdentLength + kMaxFlightPlanBytes;

struct NativeFlightPlan {
  std::string document;
  std::uint8_t destination{kFlightPlanNoDestination};
  std::string destinationIdent;
  float destinationLatitude{};
  float destinationLongitude{};
};

[[nodiscard]] std::vector<std::byte> encodeNativeFlightPlan(const NativeFlightPlan& flightPlan);
[[nodiscard]] std::optional<NativeFlightPlan> decodeNativeFlightPlan(std::span<const std::byte> body);
}
