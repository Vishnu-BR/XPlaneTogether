#include "Test.hpp"

#include "protocol/CockpitWire.hpp"
#include "protocol/StateCodec.hpp"
#include "session/CockpitLink.hpp"

#include <limits>

using namespace std::chrono_literals;
using namespace xpt::protocol;
using xpt::session::CockpitLink;
using xpt::session::CockpitPhase;

namespace {
struct Pair {
  CockpitLink host, guest;
  CockpitLink::Time time{};
  static constexpr std::uint32_t id = 0x721171;

  void invite() {
    auto offer = host.invite(id, "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf", time);
    REQUIRE(offer);
    auto received = decodeCockpitSignal(encodeCockpitSignal(*offer));
    REQUIRE(received);
    REQUIRE(!guest.receive(*received, time));
  }

  void connect() {
    invite();
    auto accepted = guest.answer(true, time);
    REQUIRE(accepted);
    REQUIRE(!host.receive(*accepted, time));
    REQUIRE(host.phase() == CockpitPhase::HostPreparing);
    REQUIRE(guest.phase() == CockpitPhase::GuestPreparing);
    auto ready = guest.guestReady(time);
    REQUIRE(ready);
    auto committed = host.receive(*ready, time);
    REQUIRE(committed);
    REQUIRE(!guest.receive(*committed, time));
    REQUIRE(host.phase() == CockpitPhase::Host);
    REQUIRE(guest.phase() == CockpitPhase::Guest);
  }
};
}

TEST_CASE("shared cockpit waits for guest consent and readiness") {
  Pair pair;
  pair.invite();
  REQUIRE(pair.host.phase() == CockpitPhase::InviteSent);
  REQUIRE(pair.guest.phase() == CockpitPhase::InviteReceived);
  REQUIRE(!pair.host.receive({CockpitVerb::Ready, Pair::id, 1, {}}, pair.time));
  REQUIRE(pair.host.phase() == CockpitPhase::InviteSent);
  auto decline = pair.guest.answer(false, pair.time);
  REQUIRE(decline);
  pair.host.receive(*decline, pair.time);
  REQUIRE(pair.host.phase() == CockpitPhase::Independent);
  REQUIRE(pair.guest.phase() == CockpitPhase::Independent);
}

TEST_CASE("shared cockpit transfers controls only after host offer and guest acceptance") {
  Pair pair;
  pair.connect();
  REQUIRE(!pair.host.receive({CockpitVerb::AcceptControls, Pair::id, 1, {}}, pair.time));
  REQUIRE(!pair.host.acceptsRemoteControls(Pair::id, 1));
  auto offer = pair.host.transferAction(pair.time);
  REQUIRE(offer);
  pair.guest.receive(*offer, pair.time);
  auto accept = pair.guest.transferAction(pair.time);
  REQUIRE(accept);
  auto owner = pair.host.receive(*accept, pair.time);
  REQUIRE(owner);
  REQUIRE(!pair.host.acceptsRemoteControls(Pair::id, 1));
  REQUIRE(pair.host.acceptsRemoteControls(Pair::id, 2));
  pair.guest.receive(*owner, pair.time);
  REQUIRE(pair.guest.guestFlying());
  auto recovery = pair.host.tick(pair.time + 900ms);
  REQUIRE(recovery);
  REQUIRE(recovery->verb == CockpitVerb::OwnerHost);
  pair.guest.receive(*recovery, pair.time + 900ms);
  REQUIRE(!pair.guest.guestFlying());
  REQUIRE(!pair.host.acceptsRemoteControls(Pair::id, 2));
}

TEST_CASE("shared cockpit times out and ignores other cockpit IDs") {
  Pair pair;
  pair.connect();
  pair.guest.receive({CockpitVerb::Leave, Pair::id + 1, 1, {}}, pair.time);
  REQUIRE(pair.guest.active());
  REQUIRE(pair.guest.tick(pair.time + 4s));
  REQUIRE(!pair.guest.receivingPose());
  REQUIRE(pair.guest.phase() == CockpitPhase::Independent);
}

TEST_CASE("declining a control handoff keeps both pilots in shared cockpit") {
  Pair pair;
  pair.connect();
  pair.guest.receive({CockpitVerb::OwnerGuest, Pair::id, 2, {}}, pair.time);
  REQUIRE(!pair.guest.guestFlying());
  REQUIRE(pair.guest.epoch() == 1);
  auto offer = pair.host.transferAction(pair.time);
  REQUIRE(offer);
  pair.guest.receive(*offer, pair.time);
  auto declined = pair.guest.declineTransfer(pair.time);
  REQUIRE(declined);
  REQUIRE(declined->verb == CockpitVerb::DeclineControls);
  REQUIRE(!pair.host.receive(*declined, pair.time));
  REQUIRE(!pair.host.transferPending());
  REQUIRE(pair.host.active());
  REQUIRE(pair.guest.active());
}

TEST_CASE("shared snapshots round trip and reject invalid data") {
  CockpitSnapshot snapshot;
  snapshot.pose.icaoType = "C172";
  snapshot.indicatedAirspeed = 98;
  snapshot.radios = {118025, 119000, 11300, 11010, 1200};
  auto decoded = decodeCockpitSnapshot(encodeCockpitSnapshot(snapshot));
  REQUIRE(decoded);
  REQUIRE(decoded->radios == snapshot.radios);
  REQUIRE(decoded->indicatedAirspeed == 98);
  snapshot.radios[4] = 7900;
  REQUIRE(!decodeCockpitSnapshot(encodeCockpitSnapshot(snapshot)));
  snapshot.radios[4] = 1200;
  snapshot.parkingBrake = std::numeric_limits<float>::quiet_NaN();
  REQUIRE(!decodeCockpitSnapshot(encodeCockpitSnapshot(snapshot)));
  auto invalid = encodeCockpitSignal({CockpitVerb::Invite, Pair::id, 1, "Aircraft/Laminar Research/../outside.acf"});
  REQUIRE(!decodeCockpitSignal(invalid));
}

TEST_CASE("extended cockpit systems round trip and reject out-of-range inputs") {
  CockpitSystems systems;
  systems.standbyRadios = {122800, 124000, 11300, 11010};
  systems.headingBugDeg = 246;
  systems.altitudeTargetFt = 4200;
  systems.verticalSpeedTargetFpm = -1200;
  systems.speedbrakeHandle = -0.5F;
  systems.switches = 3;
  systems.fuelSelector = 4;
  systems.transponderMode = 3;
  auto encoded = encodeCockpitSystems(systems);
  auto decoded = decodeCockpitSystems(encoded);
  REQUIRE(decoded);
  REQUIRE(decoded->standbyRadios == systems.standbyRadios);
  REQUIRE(decoded->headingBugDeg == systems.headingBugDeg);
  REQUIRE(decoded->altitudeTargetFt == systems.altitudeTargetFt);
  REQUIRE(decoded->verticalSpeedTargetFpm == systems.verticalSpeedTargetFpm);
  REQUIRE(decoded->speedbrakeHandle == systems.speedbrakeHandle);
  REQUIRE(decoded->switches == systems.switches);
  REQUIRE(decoded->fuelSelector == systems.fuelSelector);
  REQUIRE(decoded->transponderMode == systems.transponderMode);
  REQUIRE(!decodeCockpitSystems(std::span<const std::byte>(encoded).first(encoded.size() - 1)));
  systems.barometerInHg = std::numeric_limits<float>::infinity();
  REQUIRE(!decodeCockpitSystems(encodeCockpitSystems(systems)));
  systems.barometerInHg = 29.92F;
  systems.transponderMode = 8;
  REQUIRE(!decodeCockpitSystems(encodeCockpitSystems(systems)));
  systems.transponderMode = 3;
  systems.standbyRadios[2] = 122800;
  REQUIRE(!decodeCockpitSystems(encodeCockpitSystems(systems)));
}
