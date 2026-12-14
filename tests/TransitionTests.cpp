#include "Test.hpp"
#include "session/ModeTransition.hpp"

using namespace xpt::session;

TEST_CASE("mode transition commits only after verification") {
  ModeTransition t; auto now = std::chrono::steady_clock::now();
  REQUIRE(t.handle(TransitionEvent::Begin, now)); REQUIRE(t.handle(TransitionEvent::Prepared, now)); REQUIRE(t.handle(TransitionEvent::Accepted, now)); REQUIRE(t.handle(TransitionEvent::AircraftLoaded, now)); REQUIRE(t.handle(TransitionEvent::SnapshotApplied, now)); REQUIRE(t.handle(TransitionEvent::Verified, now));
  REQUIRE(t.mode() == FlightMode::SeparateAircraft); REQUIRE(t.handle(TransitionEvent::Committed, now)); REQUIRE(t.mode() == FlightMode::SharedCockpit);
}

TEST_CASE("mode transition timeout recovers without mode change") {
  ModeTransition t; auto now = std::chrono::steady_clock::now(); REQUIRE(t.handle(TransitionEvent::Begin, now));
  REQUIRE(t.checkTimeout(now + std::chrono::seconds(6))); REQUIRE(t.state() == TransitionState::Abort); REQUIRE(t.mode() == FlightMode::SeparateAircraft);
  REQUIRE(t.handle(TransitionEvent::RecoveryComplete, now)); REQUIRE(t.handle(TransitionEvent::RecoveryComplete, now)); REQUIRE(t.state() == TransitionState::Idle);
}
