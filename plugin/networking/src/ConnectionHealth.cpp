#include "networking/ConnectionHealth.hpp"

#include <algorithm>
#include <cmath>

namespace xpt::network {
namespace {
using namespace std::chrono_literals;
}

void ConnectionHealth::expectProof(NetworkTime now) {
  if (!lastProof_) lastProof_ = now;
}

void ConnectionHealth::confirmed(NetworkTime proofSentAt, NetworkTime now) {
  if (proofSentAt > now || now - proofSentAt > 2s) return;
  lastProof_ = now;
  if (recoverySince_ && proofSentAt >= *recoverySince_) recoveredProof_ = now;
}

bool ConnectionHealth::lost(NetworkTime now) const { return lastProof_ && now - *lastProof_ > 2500ms; }

void ConnectionHealth::startRecovery(NetworkTime now) {
  recoverySince_ = now;
  recoveredProof_.reset();
}

bool ConnectionHealth::recovered() const { return recoveredProof_.has_value(); }

bool ConnectionHealth::expired(NetworkTime now) const {
  return recoverySince_ && now - *recoverySince_ >= 10s;
}

void ConnectionHealth::finishRecovery() {
  recoverySince_.reset();
  recoveredProof_.reset();
}

void AircraftDeliveryMeter::observe(std::uint32_t sequence, std::uint64_t sentNanos, NetworkTime arrived) {
  if (!windowStart_) windowStart_ = arrived;
  if (previousSequence_) {
    const auto delta = sequence - *previousSequence_;
    if (delta == 0 || delta >= 0x80000000u) return;
    // Ignore pathological jumps instead of reporting a fabricated percentage for the window.
    if (delta <= 1800) gaps_ += delta - 1;
    if (sentNanos > previousSent_ && previousSent_ != 0 && arrived >= previousArrival_) {
      const auto arrivalMs = std::chrono::duration<double, std::milli>(arrived - previousArrival_).count();
      const auto sendMs = static_cast<double>(sentNanos - previousSent_) / 1e6;
      const auto variation = std::abs(arrivalMs - sendMs);
      if (variation < 2000.0) jitterMs_ += (variation - jitterMs_) / 16.0;
    }
  }
  previousSequence_ = sequence;
  previousSent_ = sentNanos;
  previousArrival_ = arrived;
  ++count_;
}

std::optional<AircraftDelivery> AircraftDeliveryMeter::sample(NetworkTime now) {
  if (windowStart_ && now - *windowStart_ >= 2s) {
    const auto duration = std::chrono::duration<double>(now - *windowStart_).count();
    if (count_) lastSample_ = AircraftDelivery{count_ / duration, 100.0 * gaps_ / (count_ + gaps_), jitterMs_, count_};
    else {
      lastSample_.reset();
      previousSequence_.reset();
      jitterMs_ = 0.0;
    }
    windowStart_ = now;
    count_ = 0;
    gaps_ = 0;
  }
  return lastSample_;
}
}
