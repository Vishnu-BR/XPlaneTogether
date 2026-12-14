#include "synchronization/Interpolator.hpp"

#include <algorithm>
#include <cmath>

namespace xpt::sync {
namespace {
float lerp(float a, float b, double t) { return static_cast<float>(a + (b - a) * t); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
float angle(float a, float b, double t) {
  const float delta = std::fmod(b - a + 540.0F, 360.0F) - 180.0F;
  return std::fmod(a + delta * static_cast<float>(t) + 360.0F, 360.0F);
}
}
AircraftInterpolator::AircraftInterpolator(std::chrono::milliseconds delay) : delay_(delay) {}
void AircraftInterpolator::push(TimedAircraftState sample) {
  if (!samples_.empty() && sample.receivedAt <= samples_.back().receivedAt) return;
  samples_.push_back(std::move(sample)); while (samples_.size() > 120) samples_.pop_front();
}
std::optional<xpt::protocol::AircraftState> AircraftInterpolator::sample(std::chrono::steady_clock::time_point now) const {
  if (samples_.empty()) return std::nullopt;
  const auto target = now - delay_;
  if (target <= samples_.front().receivedAt) return samples_.front().state;
  for (std::size_t i = 1; i < samples_.size(); ++i) {
    if (target <= samples_[i].receivedAt) {
      const auto span = samples_[i].receivedAt - samples_[i - 1].receivedAt;
      const auto elapsed = target - samples_[i - 1].receivedAt;
      const double t = std::clamp(std::chrono::duration<double>(elapsed).count() / std::chrono::duration<double>(span).count(), 0.0, 1.0);
      auto out = samples_[i - 1].state; const auto& b = samples_[i].state;
      out.latitudeDeg = lerp(out.latitudeDeg, b.latitudeDeg, t); out.longitudeDeg = lerp(out.longitudeDeg, b.longitudeDeg, t); out.altitudeMslM = lerp(out.altitudeMslM, b.altitudeMslM, t);
      out.pitchDeg = angle(out.pitchDeg, b.pitchDeg, t); out.rollDeg = angle(out.rollDeg, b.rollDeg, t); out.headingDeg = angle(out.headingDeg, b.headingDeg, t);
      for (std::size_t axis = 0; axis < 3; ++axis) { out.linearVelocityMps[axis] = lerp(out.linearVelocityMps[axis], b.linearVelocityMps[axis], t); out.angularVelocityRadps[axis] = lerp(out.angularVelocityRadps[axis], b.angularVelocityRadps[axis], t); }
      out.gearRatio = lerp(out.gearRatio, b.gearRatio, t); out.flapRatio = lerp(out.flapRatio, b.flapRatio, t); out.spoilerRatio = lerp(out.spoilerRatio, b.spoilerRatio, t); out.throttleRatio = lerp(out.throttleRatio, b.throttleRatio, t);
      return out;
    }
  }
  auto out = samples_.back().state;
  const double dt = std::min(std::chrono::duration<double>(target - samples_.back().receivedAt).count(), 0.25);
  constexpr double metersPerDegreeLat = 111'320.0;
  const double latRadians = out.latitudeDeg * 3.14159265358979323846 / 180.0;
  out.latitudeDeg += static_cast<double>(out.linearVelocityMps[2]) * dt / metersPerDegreeLat;
  out.longitudeDeg += static_cast<double>(out.linearVelocityMps[0]) * dt / std::max(1.0, metersPerDegreeLat * std::cos(latRadians));
  out.altitudeMslM += static_cast<double>(out.linearVelocityMps[1]) * dt;
  return out;
}
bool AircraftInterpolator::stale(std::chrono::steady_clock::time_point now, std::chrono::seconds limit) const { return samples_.empty() || now - samples_.back().receivedAt > limit; }
}
