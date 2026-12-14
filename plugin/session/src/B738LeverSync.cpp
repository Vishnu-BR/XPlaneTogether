#include "session/B738LeverSync.hpp"

namespace xpt::session {
namespace {
using namespace std::chrono_literals;
constexpr auto kPendingTime = 650ms;
constexpr auto kSendInterval = 40ms;
}

bool B738LeverSync::newerRequest(std::uint32_t request, std::uint32_t reference) {
  const auto distance = request - reference;
  return request != 0 && (reference == 0 || (distance != 0 && distance < 0x80000000u));
}

void B738LeverSync::receive(const protocol::B738LeverState& state) {
  state_ = state;
  for (auto& input : inputs_) {
    if (input.sentRequest && (state.processedRequest == input.sentRequest ||
                             newerRequest(state.processedRequest, input.sentRequest))) {
      input.sentRequest = 0;
    }
  }
}

void B738LeverSync::observe(const protocol::B738LeverPositions& positions, bool primaryMouseDown, Time now) {
  // The release frame can contain the final detent selected by the mouse.
  const bool gesture = primaryMouseDown || mouseWasDown_;
  mouseWasDown_ = primaryMouseDown;
  if (!state_ || !lastObserved_ || !gesture) {
    lastObserved_ = positions;
    return;
  }
  for (std::size_t index = 0; index < inputs_.size(); ++index) {
    const auto value = positions.values[index];
    if (value == lastObserved_->values[index]) continue;
    lastObserved_->values[index] = value;
    inputs_[index].queued = value;
    inputs_[index].queuedUntil = now + kPendingTime;
  }
}

std::optional<protocol::B738LeverInput> B738LeverSync::nextInput(Time now) const {
  if (!state_ || now < nextSend_) return std::nullopt;
  auto request = serial_ + 1;
  if (request == 0) ++request;
  protocol::B738LeverInput result{state_->positions, request, 0};
  for (std::size_t index = 0; index < inputs_.size(); ++index) {
    const auto& input = inputs_[index];
    if (!input.queued || now >= input.queuedUntil) continue;
    result.positions.values[index] = *input.queued;
    result.changed |= static_cast<std::uint8_t>(1u << index);
  }
  if (!result.changed) return std::nullopt;
  return result;
}

void B738LeverSync::sent(const protocol::B738LeverInput& input, Time now) {
  serial_ = input.request;
  nextSend_ = now + kSendInterval;
  for (std::size_t index = 0; index < inputs_.size(); ++index) {
    if (!(input.changed & (1u << index))) continue;
    auto& lever = inputs_[index];
    lever.queued.reset();
    lever.sentRequest = input.request;
    lever.holdUntil = now + kPendingTime;
  }
}

std::uint8_t B738LeverSync::mirrorMask(Time now) const {
  if (!state_) return 0;
  auto mask = protocol::kB738AllLevers;
  for (std::size_t index = 0; index < inputs_.size(); ++index) {
    const auto& lever = inputs_[index];
    if ((lever.queued && now < lever.queuedUntil) || (lever.sentRequest && now < lever.holdUntil))
      mask &= static_cast<std::uint8_t>(~(1u << index));
  }
  return mask;
}

void B738LeverSync::mirrored(const protocol::B738LeverPositions& positions, std::uint8_t mask) {
  if (!lastObserved_) lastObserved_ = positions;
  for (std::size_t index = 0; index < inputs_.size(); ++index) {
    if (mask & (1u << index)) lastObserved_->values[index] = positions.values[index];
  }
}
}
