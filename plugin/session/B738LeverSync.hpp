#pragma once

#include "protocol/CockpitWire.hpp"

#include <chrono>

namespace xpt::session {
class B738LeverSync {
 public:
  using Time = std::chrono::steady_clock::time_point;

  void receive(const protocol::B738LeverState& state);
  void observe(const protocol::B738LeverPositions& positions, bool primaryMouseDown, Time now);
  [[nodiscard]] std::optional<protocol::B738LeverInput> nextInput(Time now) const;
  void sent(const protocol::B738LeverInput& input, Time now);
  [[nodiscard]] std::uint8_t mirrorMask(Time now) const;
  [[nodiscard]] const std::optional<protocol::B738LeverState>& state() const { return state_; }
  void mirrored(const protocol::B738LeverPositions& positions, std::uint8_t mask);
  static bool newerRequest(std::uint32_t request, std::uint32_t reference);

 private:
  struct LeverInput {
    std::optional<std::uint16_t> queued;
    Time queuedUntil{};
    std::uint32_t sentRequest{};
    Time holdUntil{};
  };

  std::optional<protocol::B738LeverState> state_;
  std::optional<protocol::B738LeverPositions> lastObserved_;
  std::array<LeverInput, protocol::kB738LeverCount> inputs_{};
  std::uint32_t serial_{};
  Time nextSend_{};
  bool mouseWasDown_{};
};
}
