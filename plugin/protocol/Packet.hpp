#pragma once

#include "protocol/Types.hpp"

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace xpt::protocol {

struct DecodeError { std::string message; };

std::vector<std::byte> encodePacket(const Packet& packet);
std::optional<Packet> decodePacket(std::span<const std::byte> bytes, DecodeError* error = nullptr);

class SequenceTracker {
 public:
  bool accept(std::uint32_t sequence) noexcept;
  bool accept(std::uint32_t sequence, std::uint64_t timestampNanos, std::uint64_t nowNanos,
              std::chrono::nanoseconds maxAge);
  void reset() noexcept;

 private:
  bool initialized_{false};
  std::uint32_t newest_{0};
};

}
