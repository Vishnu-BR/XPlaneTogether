#include "Test.hpp"
#include "synchronization/Interpolator.hpp"

using namespace xpt::sync;

TEST_CASE("interpolates heading across north") {
  auto start = std::chrono::steady_clock::now(); AircraftInterpolator i(std::chrono::milliseconds(0));
  xpt::protocol::AircraftState a; a.headingDeg = 350; xpt::protocol::AircraftState b = a; b.headingDeg = 10; b.latitudeDeg = 2;
  i.push({start, a}); i.push({start + std::chrono::milliseconds(100), b}); auto s = i.sample(start + std::chrono::milliseconds(50));
  REQUIRE(s); REQUIRE_NEAR(s->latitudeDeg, 1.0, 1e-9); REQUIRE(s->headingDeg < 1.0F || s->headingDeg > 359.0F);
}

TEST_CASE("extrapolation is bounded") {
  auto start = std::chrono::steady_clock::now(); AircraftInterpolator i(std::chrono::milliseconds(0)); xpt::protocol::AircraftState a; a.altitudeMslM = 100; a.linearVelocityMps[1] = 10; i.push({start, a});
  auto s = i.sample(start + std::chrono::seconds(2)); REQUIRE(s); REQUIRE_NEAR(s->altitudeMslM, 102.5, 0.001);
}

TEST_CASE("position interpolation crosses the date line without circling the globe") {
  auto start = std::chrono::steady_clock::now();
  AircraftInterpolator interpolator(std::chrono::milliseconds(0));
  xpt::protocol::AircraftState west, east;
  west.longitudeDeg = 179;
  east.longitudeDeg = -179;
  west.rollDeg = -5;
  east.rollDeg = -15;
  interpolator.push({start, west});
  interpolator.push({start + std::chrono::milliseconds(100), east});
  auto middle = interpolator.sample(start + std::chrono::milliseconds(50));
  REQUIRE(middle);
  REQUIRE_NEAR(std::abs(middle->longitudeDeg), 180.0, 1e-5);
  REQUIRE_NEAR(middle->rollDeg, -10.0F, 1e-5);
}
