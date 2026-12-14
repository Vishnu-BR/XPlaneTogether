#include "Test.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <chrono>
#include <limits>

using namespace xpt::protocol;

TEST_CASE("packet round trip") {
  Packet p; p.kind = MessageKind::AircraftState; p.sequence = 42; p.ownershipEpoch = 7; p.monotonicNanos = 123456;
  p.payload = {std::byte{1}, std::byte{2}, std::byte{3}};
  auto encoded = encodePacket(p); auto decoded = decodePacket(encoded);
  REQUIRE(decoded); REQUIRE(decoded->sequence == 42); REQUIRE(decoded->ownershipEpoch == 7); REQUIRE(decoded->payload == p.payload);
}

TEST_CASE("packet rejects corruption and oversize") {
  Packet p; p.payload = {std::byte{1}, std::byte{2}}; auto encoded = encodePacket(p);
  encoded.back() ^= std::byte{0xFF}; REQUIRE(!decodePacket(encoded));
  p.payload.resize(kMaxPayloadBytes + 1); REQUIRE(encodePacket(p).empty());
}

TEST_CASE("aircraft state round trip and validation") {
  AircraftState s; s.latitudeDeg = 12.3; s.longitudeDeg = 77.4; s.altitudeMslM = 1000; s.headingDeg = 359; s.icaoType = "B738"; s.livery = "Test"; s.onGround = true;
  auto bytes = encodeAircraftState(s); auto decoded = decodeAircraftState(bytes);
  REQUIRE(decoded); REQUIRE_NEAR(decoded->latitudeDeg, 12.3, 1e-9); REQUIRE(decoded->icaoType == "B738"); REQUIRE(decoded->onGround);
  s.latitudeDeg = 120; REQUIRE(!decodeAircraftState(encodeAircraftState(s)));
}

TEST_CASE("sequence tracker rejects duplicate out of order and stale") {
  SequenceTracker tracker; using namespace std::chrono_literals;
  REQUIRE(tracker.accept(10, 1000, 1100, 1s)); REQUIRE(!tracker.accept(10, 1000, 1100, 1s)); REQUIRE(!tracker.accept(9, 1000, 1100, 1s)); REQUIRE(tracker.accept(11, 1000, 1100, 1s)); REQUIRE(!tracker.accept(12, 0, 2'000'000'000, 1s));
}

TEST_CASE("aircraft state rejects values unsafe for the renderer") {
  AircraftState aircraft;
  aircraft.linearVelocityMps[0] = std::numeric_limits<float>::quiet_NaN();
  REQUIRE(!decodeAircraftState(encodeAircraftState(aircraft)));
  aircraft.linearVelocityMps[0] = 0;
  aircraft.gearRatio = 2.0F;
  REQUIRE(!decodeAircraftState(encodeAircraftState(aircraft)));
  aircraft.gearRatio = 1.0F;
  aircraft.livery = "../livery";
  REQUIRE(!decodeAircraftState(encodeAircraftState(aircraft)));
}

TEST_CASE("position sequence accepts wraparound without comparing peer clocks") {
  SequenceTracker tracker;
  REQUIRE(tracker.accept(0xFFFFFFFFu));
  REQUIRE(tracker.accept(0));
  REQUIRE(!tracker.accept(0xFFFFFFFFu));
}
