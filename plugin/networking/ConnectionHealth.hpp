#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace xpt::network {
using NetworkTime = std::chrono::steady_clock::time_point;

class ConnectionHealth {
 public:
  [[nodiscard]] bool checking() const { return lastProof_.has_value(); }
  void expectProof(NetworkTime now);
  void confirmed(NetworkTime proofSentAt, NetworkTime now);
  [[nodiscard]] bool lost(NetworkTime now) const;
  void startRecovery(NetworkTime now);
  [[nodiscard]] bool recovered() const;
  [[nodiscard]] bool expired(NetworkTime now) const;
  void finishRecovery();

 private:
  std::optional<NetworkTime> lastProof_;
  std::optional<NetworkTime> recoverySince_;
  std::optional<NetworkTime> recoveredProof_;
};

struct AircraftDelivery {
  double updatesHz{};
  double gapPercent{};
  double jitterMs{};
  std::uint32_t packets{};
};

class AircraftDeliveryMeter {
 public:
  void observe(std::uint32_t sequence, std::uint64_t sentNanos, NetworkTime arrived);
  [[nodiscard]] std::optional<AircraftDelivery> sample(NetworkTime now);

 private:
  std::optional<std::uint32_t> previousSequence_;
  std::uint64_t previousSent_{};
  NetworkTime previousArrival_{};
  std::optional<NetworkTime> windowStart_;
  std::uint32_t count_{};
  std::uint32_t gaps_{};
  double jitterMs_{};
  std::optional<AircraftDelivery> lastSample_;
};
}
