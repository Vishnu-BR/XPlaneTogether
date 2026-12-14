#include "synchronization/Interpolator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace xpt::sync {
namespace {
float lerp(float a, float b, double t) { return static_cast<float>(a + (b - a) * t); }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
double angle(double a, double b, double t) {
  return std::remainder(a + std::remainder(b - a, 360.0) * t, 360.0);
}
float heading(double degrees) {
  const auto wrapped = std::fmod(degrees, 360.0);
  return static_cast<float>(wrapped < 0 ? wrapped + 360.0 : wrapped);
}

void blendAnimation(protocol::AircraftAnimation& a, const protocol::AircraftAnimation& b, double t) {
  using Animation = protocol::AircraftAnimation;
  for (const auto field : {&Animation::slats, &Animation::reversers, &Animation::noseWheelDeg,
                           &Animation::wheelRadPerSec, &Animation::noseDeflectionM, &Animation::mainDeflectionM,
                           &Animation::propRadPerSec}) a.*field = lerp(a.*field, b.*field, t);
  for (std::size_t i = 0; i < a.yoke.size(); ++i) a.yoke[i] = lerp(a.yoke[i], b.yoke[i], t);
  for (std::size_t i = 0; i < a.engineRadPerSec.size(); ++i)
    a.engineRadPerSec[i] = lerp(a.engineRadPerSec[i], b.engineRadPerSec[i], t);
}
}
AircraftInterpolator::AircraftInterpolator(std::chrono::milliseconds delay) : delay_(delay) {}
void AircraftInterpolator::push(TimedAircraftState sample) {
  if (!samples_.empty() && sample.receivedAt <= samples_.back().receivedAt) return;
  if (!samples_.empty() && samples_.back().state.icaoType != sample.state.icaoType) samples_.clear();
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
      out.latitudeDeg = lerp(out.latitudeDeg, b.latitudeDeg, t);
      out.longitudeDeg = angle(out.longitudeDeg, b.longitudeDeg, t);
      out.altitudeMslM = lerp(out.altitudeMslM, b.altitudeMslM, t);
      out.pitchDeg = static_cast<float>(angle(out.pitchDeg, b.pitchDeg, t));
      out.rollDeg = static_cast<float>(angle(out.rollDeg, b.rollDeg, t));
      out.headingDeg = heading(angle(out.headingDeg, b.headingDeg, t));
      for (std::size_t axis = 0; axis < 3; ++axis) { out.linearVelocityMps[axis] = lerp(out.linearVelocityMps[axis], b.linearVelocityMps[axis], t); out.angularVelocityRadps[axis] = lerp(out.angularVelocityRadps[axis], b.angularVelocityRadps[axis], t); }
      out.gearRatio = lerp(out.gearRatio, b.gearRatio, t); out.flapRatio = lerp(out.flapRatio, b.flapRatio, t); out.spoilerRatio = lerp(out.spoilerRatio, b.spoilerRatio, t); out.throttleRatio = lerp(out.throttleRatio, b.throttleRatio, t);
      if (out.animation && b.animation) blendAnimation(*out.animation, *b.animation, t);
      else if (t >= 0.5) out.animation = b.animation;
      return out;
    }
  }
  auto out = samples_.back().state;
  const double dt = std::min(std::chrono::duration<double>(target - samples_.back().receivedAt).count(), 0.25);
  constexpr double metersPerDegreeLat = 111'320.0;
  const double latRadians = out.latitudeDeg * 3.14159265358979323846 / 180.0;
  out.latitudeDeg = std::clamp(out.latitudeDeg + out.linearVelocityMps[2] * dt / metersPerDegreeLat, -90.0, 90.0);
  out.longitudeDeg = std::remainder(out.longitudeDeg + out.linearVelocityMps[0] * dt /
                                    std::max(1.0, metersPerDegreeLat * std::cos(latRadians)), 360.0);
  out.altitudeMslM += static_cast<double>(out.linearVelocityMps[1]) * dt;
  if (!out.onGround) {
    const auto degPerRad = 180.0 / std::numbers::pi;
    out.rollDeg = static_cast<float>(std::remainder(out.rollDeg + out.angularVelocityRadps[0] * dt * degPerRad, 360.0));
    out.pitchDeg = static_cast<float>(std::remainder(out.pitchDeg + out.angularVelocityRadps[1] * dt * degPerRad, 360.0));
    out.headingDeg = heading(out.headingDeg + out.angularVelocityRadps[2] * dt * degPerRad);
  }
  return out;
}
bool AircraftInterpolator::stale(std::chrono::steady_clock::time_point now, std::chrono::milliseconds limit) const {
  return samples_.empty() || now - samples_.back().receivedAt > limit;
}
}
