#pragma once

#include "protocol/Types.hpp"

#include <chrono>
#include <cstddef>
#include <deque>
#include <optional>

namespace xpt::sync {
struct TimedAircraftState { std::chrono::steady_clock::time_point receivedAt; xpt::protocol::AircraftState state; };
class AircraftInterpolator {
 public:
  explicit AircraftInterpolator(std::chrono::milliseconds delay = std::chrono::milliseconds(100));
  void setDelay(std::chrono::milliseconds delay) { delay_ = delay; }
  void push(TimedAircraftState sample);
  std::optional<xpt::protocol::AircraftState> sample(std::chrono::steady_clock::time_point now) const;
  [[nodiscard]] bool stale(std::chrono::steady_clock::time_point now,
                           std::chrono::milliseconds limit = std::chrono::seconds(3)) const;
  [[nodiscard]] std::size_t size() const noexcept { return samples_.size(); }
 private:
  std::chrono::milliseconds delay_;
  std::deque<TimedAircraftState> samples_;
};
}
