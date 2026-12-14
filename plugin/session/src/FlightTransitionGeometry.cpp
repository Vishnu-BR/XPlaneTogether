#include "session/FlightTransitionGeometry.hpp"

#include <cmath>
#include <numbers>

namespace xpt::session {
namespace {
constexpr double kMetersPerDegree = 111320.0;
constexpr double kRadiansPerDegree = std::numbers::pi / 180.0;

double horizontalSpeed(const protocol::AircraftState& aircraft) {
  const auto& v = aircraft.linearVelocityMps;
  return std::hypot(v[0], v[2]);
}

bool stable(const protocol::AircraftState& aircraft) {
  return !aircraft.onGround && aircraft.engineBits != 0 && horizontalSpeed(aircraft) >= 24.0 &&
         std::abs(aircraft.pitchDeg) <= 12.0 && std::abs(aircraft.rollDeg) <= 20.0 &&
         std::abs(aircraft.linearVelocityMps[1]) <= 12.0;
}

bool close(const protocol::AircraftState& local, const protocol::AircraftState& peer, double verticalLimit) {
  const double north = (local.latitudeDeg - peer.latitudeDeg) * kMetersPerDegree;
  const double east = std::remainder(local.longitudeDeg - peer.longitudeDeg, 360.0) * kMetersPerDegree *
                      std::cos(local.latitudeDeg * kRadiansPerDegree);
  return std::hypot(north, east) <= 1000.0 && std::abs(local.altitudeMslM - peer.altitudeMslM) <= verticalLimit;
}
}

bool isParked(const protocol::AircraftState& aircraft) {
  const auto& v = aircraft.linearVelocityMps;
  return aircraft.onGround && std::hypot(v[0], v[1], v[2]) <= 2.0F;
}

bool canRendezvous(const protocol::AircraftState& local, const protocol::AircraftState& peer) {
  return stable(local) && stable(peer) && close(local, peer, 90.0) &&
         std::abs(std::remainder(local.headingDeg - peer.headingDeg, 360.0F)) <= 30.0 &&
         std::hypot(local.linearVelocityMps[0] - peer.linearVelocityMps[0],
                    local.linearVelocityMps[2] - peer.linearVelocityMps[2]) <= 40.0;
}

bool canJoinFlight(EntryMode mode, const protocol::AircraftState& local, const protocol::AircraftState& peer) {
  if (mode == EntryMode::Parked) return isParked(local) && isParked(peer) && close(local, peer, 60.0);
  return local.icaoType == peer.icaoType && canRendezvous(local, peer);
}

std::optional<protocol::AircraftState> formationDeparture(const protocol::AircraftState& host) {
  if (!stable(host) || !(std::abs(host.latitudeDeg) < 85.0)) return std::nullopt;
  const auto angle = host.headingDeg * kRadiansPerDegree;
  constexpr double behind = 160.0;
  constexpr double right = 240.0;
  const double east = right * std::cos(angle) - behind * std::sin(angle);
  const double north = -right * std::sin(angle) - behind * std::cos(angle);
  auto departure = host;
  departure.latitudeDeg += north / kMetersPerDegree;
  departure.longitudeDeg = std::remainder(
      host.longitudeDeg + east / (kMetersPerDegree * std::cos(host.latitudeDeg * kRadiansPerDegree)), 360.0);
  departure.altitudeMslM += 25.0;
  return departure;
}
}
