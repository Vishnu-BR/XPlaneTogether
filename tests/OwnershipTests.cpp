#include "Test.hpp"
#include "session/ControlOwnership.hpp"

using namespace xpt::session;

TEST_CASE("control transfer uses acknowledged epoch") {
  ControlOwnership ownership; REQUIRE(ownership.mayApplyControls(Participant::Host, 1));
  REQUIRE(ownership.requestControls(Participant::Guest)); REQUIRE(!ownership.mayApplyControls(Participant::Host, 1));
  REQUIRE(ownership.accept(Participant::Guest)); REQUIRE(ownership.snapshot().epoch == 2); REQUIRE(ownership.mayApplyControls(Participant::Guest, 2)); REQUIRE(!ownership.mayApplyControls(Participant::Host, 1));
}

TEST_CASE("host reclaims after disconnect") {
  ControlOwnership ownership; REQUIRE(ownership.offerControls(Participant::Host, Participant::Guest)); REQUIRE(ownership.accept(Participant::Guest));
  ownership.peerDisconnected(Participant::Guest, Participant::Host); REQUIRE(ownership.snapshot().pilotFlying == Participant::Host); REQUIRE(ownership.snapshot().epoch == 3);
}
