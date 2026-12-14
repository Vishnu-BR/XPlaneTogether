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
