#include "Test.hpp"
#include "config/Settings.hpp"
#include "networking/ConnectionHealth.hpp"
#include "protocol/EnvironmentWire.hpp"
#include "protocol/NativeFlightPlanWire.hpp"
#include "protocol/SessionWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <chrono>
#include <filesystem>
#include <limits>
#include <random>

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
TEST_CASE("Direct-path recovery requires a fresh matching probe") {
  using namespace std::chrono_literals;
  using xpt::network::ConnectionHealth;
  using xpt::network::NetworkTime;
  ConnectionHealth health;
  const auto start = NetworkTime{} + 4s;
  REQUIRE(!health.lost(start + 20s));
  health.confirmed(start, start + 20ms);
  REQUIRE(!health.lost(start + 2s));
  REQUIRE(health.lost(start + 3s));
  health.startRecovery(start + 3s);
  health.confirmed(start + 2900ms, start + 3100ms);
  REQUIRE(!health.recovered());
  health.confirmed(start + 3200ms, start + 3230ms);
  REQUIRE(health.recovered());
  health.finishRecovery();
  REQUIRE(!health.expired(start + 20s));
  health.startRecovery(start + 4s);
  REQUIRE(health.expired(start + 14s));
}

TEST_CASE("Position delivery reports timing variation and sequence gaps") {
  using namespace std::chrono_literals;
  xpt::network::AircraftDeliveryMeter meter;
  const auto start = xpt::network::NetworkTime{} + 4s;
  meter.observe(10, 1000000000, start);
  meter.observe(11, 1020000000, start + 25ms);
  meter.observe(13, 1060000000, start + 60ms);
  meter.observe(12, 1040000000, start + 70ms);
  REQUIRE(!meter.sample(start + 400ms));
  const auto report = meter.sample(start + 2s);
  REQUIRE(report && report->packets == 3);
  REQUIRE(report->updatesHz == 1.5);
  REQUIRE(report->gapPercent == 25.0);
  REQUIRE(report->jitterMs > 0.0);
  REQUIRE(!meter.sample(start + 4s));
}

TEST_CASE("Pilot and environment messages validate fields before accepting them") {
  using namespace xpt::protocol;
  const PilotIdentity identity{"Captain V", "XPT-01", 12404, true, true};
  REQUIRE(decodePilotIdentity(encodePilotIdentity(identity)) == identity);
  auto brokenIdentity = encodePilotIdentity(identity);
  brokenIdentity.back() = std::byte{0};
  REQUIRE(!decodePilotIdentity(brokenIdentity));

  EnvironmentState state;
  state.cockpit = 44;
  state.clock = SimClock{42700.0F, 200};
  state.weather.emplace();
  state.weather->latitude = 45.5F;
  state.weather->longitude = -122.0F;
  state.weather->pressurePa = 101300;
  state.weather->visibilityM = 13500;
  state.weather->ceilingFt = 15000;
  state.weather->wind.front().speedMps = 12;
  auto bytes = encodeEnvironment(state);
  const auto decoded = decodeEnvironment(bytes);
  REQUIRE(decoded && decoded->cockpit == 44 && decoded->clock && decoded->weather);
  REQUIRE(decoded->clock->day == 200);
  REQUIRE(decoded->weather->wind.front().speedMps == 12);
  bytes.pop_back();
  REQUIRE(!decodeEnvironment(bytes));
  state.weather->pressurePa = -200;
  REQUIRE(encodeEnvironment(state).empty());
}

TEST_CASE("Separate-aircraft animation keeps a bounded independent packet") {
  using namespace xpt::protocol;
  AircraftAnimation animation;
  animation.reversers = .5F;
  animation.engineRadPerSec[1] = 900;
  animation.noseWheelDeg = -25;
  const auto decoded = decodeAircraftAnimation(encodeAircraftAnimation("B738", animation));
  REQUIRE(decoded && decoded->first == "B738");
  REQUIRE(decoded->second.reversers == .5F);
  REQUIRE(decoded->second.engineRadPerSec[1] == 900);
  animation.yoke.front() = 1.5F;
  REQUIRE(encodeAircraftAnimation("B738", animation).empty());
  REQUIRE(!decodeAircraftAnimation({}));
}

TEST_CASE("Native navigation plan rejects inconsistent and oversized waypoint documents") {
  const std::string prefix = "I\r\n1100 Version\r\nCYCLE 2410\r\nADEP KPDX\r\nADES KSEA\r\n";
  NativeFlightPlan plan{prefix + "NUMENR 2\r\n1 KPDX ADEP 0 45.6 -122.6\r\n1 KSEA ADES 0 47.4 -122.3\r\n",
                        1, "KSEA", 47.4F, -122.3F};
  const auto decoded = decodeNativeFlightPlan(encodeNativeFlightPlan(plan));
  REQUIRE(decoded && decoded->document == plan.document && decoded->destinationIdent == "KSEA");
  plan.document = prefix + "NUMENR 2\n1 KPDX DRCT 0 45 -122\n";
  REQUIRE(encodeNativeFlightPlan(plan).empty());
  plan.document = prefix + "NUMENR 1\n1 ../../foo DRCT 0 45 -122\n";
  REQUIRE(encodeNativeFlightPlan(plan).empty());
  plan.document = prefix + "NUMENR 1\n1 KPDX DRCT 0 105 -122\n";
  REQUIRE(encodeNativeFlightPlan(plan).empty());
  REQUIRE(decodeNativeFlightPlan(encodeNativeFlightPlan(NativeFlightPlan{})));
  REQUIRE(!decodeNativeFlightPlan(std::vector<std::byte>(kMaxNativePlanPayload + 1)));
}

TEST_CASE("User settings round-trip through the XPlaneTogether preferences file") {
  struct ScratchFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("xpt-settings-" + std::to_string(std::random_device{}()) + ".txt");
    ~ScratchFile() { std::error_code ignored; std::filesystem::remove(path, ignored); }
  } file;
  xpt::config::Settings settings;
  settings.pilot.name = "First Officer";
  settings.pilot.callsign = "XPT-02";
  settings.pilot.shareWeather = true;
  settings.updateHz = 20;
  settings.interpolationMs = 150;
  settings.rememberPeer = true;
  settings.rememberedPeer = "Test pilot (XPT)";
  REQUIRE(xpt::config::saveSettings(file.path, settings));
  settings.updateHz = 15;
  REQUIRE(xpt::config::saveSettings(file.path, settings));
  const auto loaded = xpt::config::readSettings(file.path);
  REQUIRE(loaded.pilot == settings.pilot);
  REQUIRE(loaded.updateHz == 15);
  REQUIRE(loaded.interpolationMs == 150);
  REQUIRE(loaded.rememberedPeer == settings.rememberedPeer);
}
