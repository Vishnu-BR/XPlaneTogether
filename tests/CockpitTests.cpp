#include "Test.hpp"

#include "protocol/B738AvionicsWire.hpp"
#include "protocol/CockpitPanelWire.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/Sf50Wire.hpp"
#include "protocol/StateCodec.hpp"
#include "session/B738LeverSync.hpp"
#include "session/CockpitLink.hpp"
#include "session/FlightTransitionGeometry.hpp"

#include <limits>

using namespace std::chrono_literals;
using namespace xpt::protocol;
using xpt::session::CockpitLink;
using xpt::session::CockpitPhase;
using xpt::session::EntryMode;

TEST_CASE("Airborne request and invitation require separate consent and preserve entry mode") {
  CockpitLink host, guest;
  const auto time = CockpitLink::Time{} + 1s;
  constexpr auto model = "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf";
  const auto request = guest.requestJoin(28, time);
  REQUIRE(request && request->verb == CockpitVerb::RequestJoin);
  REQUIRE(decodeCockpitSignal(encodeCockpitSignal(*request)));
  host.receive(*request, time);
  REQUIRE(host.phase() == CockpitPhase::JoinRequested);
  REQUIRE(guest.phase() == CockpitPhase::JoinRequestSent);
  REQUIRE(!host.invite(29, model, time, EntryMode::Airborne));
  const auto invite = host.invite(28, model, time, EntryMode::Airborne);
  REQUIRE(invite && invite->verb == CockpitVerb::InviteAirborne);
  const auto decoded = decodeCockpitSignal(encodeCockpitSignal(*invite));
  REQUIRE(decoded && decoded->airframe == model);
  guest.receive(*decoded, time);
  REQUIRE(guest.phase() == CockpitPhase::InviteReceived);
  REQUIRE(guest.entryMode() == EntryMode::Airborne);
  REQUIRE(!guest.loadAircraft(time));
  const auto accept = guest.answer(true, time);
  REQUIRE(accept);
  host.receive(*accept, time);
  REQUIRE(host.phase() == CockpitPhase::HostPreparing);
  const auto ready = guest.guestReady(time);
  REQUIRE(ready);
  const auto commit = host.receive(*ready, time);
  REQUIRE(commit);
  guest.receive(*commit, time);
  REQUIRE(host.phase() == CockpitPhase::Host);
  REQUIRE(guest.phase() == CockpitPhase::Guest);
  REQUIRE(guest.entryMode() == EntryMode::Airborne);
}

TEST_CASE("Airborne entry rejects unstable and mismatched aircraft and places departure to the right and aft") {
  AircraftState host;
  host.icaoType = "C172";
  host.latitudeDeg = 45;
  host.longitudeDeg = 179.999;
  host.altitudeMslM = 2000;
  host.headingDeg = 1;
  host.engineBits = 1;
  host.linearVelocityMps[2] = 50;
  auto guest = host;
  guest.headingDeg = 359;
  guest.longitudeDeg = -179.999;
  REQUIRE(xpt::session::canJoinFlight(EntryMode::Airborne, host, guest));
  REQUIRE(!xpt::session::canJoinFlight(EntryMode::Parked, host, guest));
  guest.rollDeg = 25;
  REQUIRE(!xpt::session::canJoinFlight(EntryMode::Airborne, host, guest));
  guest.rollDeg = 0;
  guest.icaoType = "B738";
  REQUIRE(xpt::session::canRendezvous(host, guest));
  REQUIRE(!xpt::session::canJoinFlight(EntryMode::Airborne, host, guest));
  const auto departure = xpt::session::formationDeparture(host);
  REQUIRE(departure);
  REQUIRE(departure->latitudeDeg < host.latitudeDeg);
  REQUIRE(departure->longitudeDeg < -179.99);
  REQUIRE(departure->altitudeMslM == 2025);
  REQUIRE(departure->linearVelocityMps == host.linearVelocityMps);
}

TEST_CASE("Expanded cockpit inputs and state enforce a bounded packet layout") {
  const auto pressed = decodePanelInput(encodePanelInput({PanelEvent::Press, 17, 0}));
  REQUIRE(pressed && pressed->control == 17 && pressed->event == PanelEvent::Press);
  REQUIRE(decodePanelInput(encodePanelInput({PanelEvent::Release, 17, 0})));
  REQUIRE(!decodePanelInput(encodePanelInput({PanelEvent::Press, 17, 1})));
  REQUIRE(!decodePanelInput(encodePanelInput({PanelEvent::Position, 17, kPanelUnavailable})));
  REQUIRE(!decodePanelInput(encodePanelInput({static_cast<PanelEvent>(4), 0, 0})));
  REQUIRE(decodePanelInput(encodePanelInput({PanelEvent::Position, 17, 250}))->position == 250);

  const PanelState state(kPanelMaxFields, kPanelUnavailable);
  auto body = encodePanelState(state);
  REQUIRE(body.size() == 1 + 2 * state.size());
  REQUIRE(decodePanelState(body) == state);
  body.pop_back();
  REQUIRE(!decodePanelState(body));
  REQUIRE(encodePanelState(PanelState(kPanelMaxFields + 1)).empty());
}

TEST_CASE("Vision Jet inputs enforce the fixed system and G1000 command sets") {
  REQUIRE(decodeSf50Input(encodeSf50Input({0, static_cast<std::uint8_t>(Sf50Panel::GearDown)})));
  REQUIRE(decodeSf50Input(encodeSf50Input({1, 0})));
  REQUIRE(decodeSf50Input(encodeSf50Input({2, static_cast<std::uint8_t>(kSf50GpsKeys.size() - 1)})));
  REQUIRE(!decodeSf50Input(encodeSf50Input({0, static_cast<std::uint8_t>(Sf50Panel::Count)})));
  REQUIRE(!decodeSf50Input(encodeSf50Input({2, static_cast<std::uint8_t>(kSf50GpsKeys.size())})));
  REQUIRE(!decodeSf50Input(encodeSf50Input({3, 0})));

  Sf50Systems systems;
  systems.positions[static_cast<std::size_t>(Sf50Switch::Fan)] = 2;
  systems.modes = 2;
  auto encoded = encodeSf50Systems(systems);
  const auto decoded = decodeSf50Systems(encoded);
  REQUIRE(decoded);
  REQUIRE(decoded->positions == systems.positions);
  REQUIRE(decoded->modes == systems.modes);
  encoded.back() = std::byte{3};
  REQUIRE(!decodeSf50Systems(encoded));
}

TEST_CASE("Vision Jet active route snapshot has a bounded window and safe display text") {
  CockpitRoute route;
  route.total = 100;
  route.first = 50;
  route.active = 60;
  route.legs.resize(kCockpitRouteLegs);
  route.legs[10] = {{'K', 'P', 'D', 'X', ' ', ' ', ' ', ' '}, 3450};
  auto payload = encodeCockpitRoute(route);
  REQUIRE(encodePacket(cockpitPacket(MessageKind::Sf50RouteSnapshot, 50, 1, payload)).size() <= 544);
  auto decoded = decodeCockpitRoute(payload);
  REQUIRE(decoded);
  REQUIRE(decoded->total == 100);
  REQUIRE(decoded->first == 50);
  REQUIRE(decoded->active == 60);
  REQUIRE(decoded->legs[10].ident == route.legs[10].ident);
  REQUIRE(decoded->legs[10].feet == 3450);
  payload[2] = std::byte{99};
  REQUIRE(!decodeCockpitRoute(payload));
  payload[2] = std::byte{60};
  payload[3] = std::byte{1};
  REQUIRE(!decodeCockpitRoute(payload));
  REQUIRE(decodeCockpitRoute(encodeCockpitRoute(CockpitRoute{})));
}

TEST_CASE("737 systems requests require a valid fixed control and position") {
  const auto button = static_cast<std::uint8_t>(B738Button::ApuDown);
  REQUIRE(decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::Button, button, 0})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::Button, button, 1})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput(
      {B738InputKind::Button, static_cast<std::uint8_t>(B738Button::Count), 0})));
  REQUIRE(decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::ReleaseApu, 0, 0})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::ReleaseApu, 1, 0})));
  REQUIRE(decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::FuelPump, 2, 1})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::FuelPump, 3, 1})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::FuelPump, 2, 2})));
  REQUIRE(decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::CduKey, 0, 1})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput({B738InputKind::CduKey, 0, 2})));
  REQUIRE(!decodeB738SystemsInput(encodeB738SystemsInput(
      {B738InputKind::CduKey, static_cast<std::uint8_t>(kB738CduKeys.size()), 0})));
}

TEST_CASE("737 overhead and both CDU snapshots fit a bounded cockpit packet") {
  B738OverheadSnapshot overhead;
  overhead.switches[static_cast<std::size_t>(B738Switch::PackRight)] = 2;
  overhead.mcpLights = 1u << (kB738McpLabels.size() - 1);
  auto body = encodeB738Overhead(overhead);
  const auto state = decodeB738Overhead(body);
  REQUIRE(state);
  REQUIRE(state->switches == overhead.switches);
  REQUIRE(state->mcpLights == overhead.mcpLights);
  body.front() = std::byte{2};
  REQUIRE(!decodeB738Overhead(body));
  body = encodeB738Overhead(overhead);
  body[kB738SwitchCount] |= std::byte{0x80};
  REQUIRE(!decodeB738Overhead(body));

  B738CduScreen screen;
  for (auto& row : screen.rows) row.fill(' ');
  screen.rows.back().back() = 'Z';
  screen.execute = true;
  auto text = encodeB738Cdu(screen);
  for (const auto kind : {MessageKind::B738Cdu1Snapshot, MessageKind::B738Cdu2Snapshot}) {
    const auto packet = cockpitPacket(kind, 50, 1, text);
    const auto wire = encodePacket(packet);
    REQUIRE(wire.size() <= 544);
    const auto decoded = decodePacket(wire);
    REQUIRE(decoded);
    REQUIRE(decoded->kind == kind);
    const auto cdu = decodeB738Cdu(std::span<const std::byte>(decoded->payload).subspan(4));
    REQUIRE(cdu);
    REQUIRE(cdu->execute);
    REQUIRE(cdu->rows == screen.rows);
  }
  text.back() = std::byte{0};
  REQUIRE(!decodeB738Cdu(text));
  text.pop_back();
  REQUIRE(!decodeB738Cdu(text));
}

TEST_CASE("cockpit command packets carry only recognized switch and avionics actions") {
  for (auto command : {CockpitCommand::FlapsDown, CockpitCommand::Com1FineUp833, CockpitCommand::Nav2CoarseDown,
                       CockpitCommand::TransponderClear, CockpitCommand::TransponderDigit7,
                       CockpitCommand::TransponderAltitude, CockpitCommand::B738PositionLightsUp,
                       CockpitCommand::B738McpSpeedDown}) {
    const std::array body{static_cast<std::byte>(command)};
    REQUIRE(decodeCockpitCommand(body) == command);
  }
  REQUIRE(!decodeCockpitCommand({}));
  REQUIRE(!decodeCockpitCommand(std::array{std::byte{0xFF}}));
  REQUIRE(!decodeCockpitCommand(std::array{static_cast<std::byte>(CockpitCommand::StarterEngage1)}));
  REQUIRE(!decodeCockpitCommand(std::array{static_cast<std::byte>(CockpitCommand::TransponderDigit7), std::byte{0}}));
}

TEST_CASE("stock 737 panel state round trips and rejects invalid selector and speed values") {
  B738PanelSnapshot panel;
  panel.selectedSpeed = 0.78F;
  panel.speedbrakeLever = 0.0889F;
  panel.landingLights = {0.0F, 1.0F, 1.0F, 0.0F};
  panel.positionLights = -1;
  panel.taxiLights = 2;
  panel.transponderSelector = 3;
  panel.mach = true;
  panel.parkingValve = true;
  const auto body = encodeB738Panel(panel);
  const auto decoded = decodeB738Panel(body);
  REQUIRE(decoded);
  REQUIRE(decoded->selectedSpeed == panel.selectedSpeed);
  REQUIRE(decoded->speedbrakeLever == panel.speedbrakeLever);
  REQUIRE(decoded->landingLights == panel.landingLights);
  REQUIRE(decoded->positionLights == panel.positionLights);
  REQUIRE(decoded->taxiLights == panel.taxiLights);
  REQUIRE(decoded->transponderSelector == panel.transponderSelector);
  REQUIRE(decoded->mach && decoded->parkingValve);
  REQUIRE(!decodeB738Panel(std::span<const std::byte>(body).first(body.size() - 1)));

  panel.transponderSelector = 6;
  REQUIRE(!decodeB738Panel(encodeB738Panel(panel)));
  panel.transponderSelector = 5;
  panel.selectedSpeed = 2.1F;
  REQUIRE(!decodeB738Panel(encodeB738Panel(panel)));
  panel.selectedSpeed = 0.8F;
  panel.speedbrakeLever = 1.01F;
  REQUIRE(!decodeB738Panel(encodeB738Panel(panel)));
}

TEST_CASE("737 lever packets reject unknown masks, detents and speedbrake travel") {
  B738LeverInput input{{{2, static_cast<std::uint16_t>(B738Gear::Off), 89}}, 7, 0x07};
  const auto encoded = encodeB738LeverInput(input);
  const auto decoded = decodeB738LeverInput(encoded);
  REQUIRE(decoded);
  REQUIRE(decoded->positions == input.positions);
  REQUIRE(decoded->request == 7);
  REQUIRE(decoded->changed == 0x07);
  const auto state = decodeB738LeverState(encodeB738LeverState({input.positions, 7}));
  REQUIRE(state);
  REQUIRE(state->positions == input.positions);
  REQUIRE(state->processedRequest == 7);

  input.changed = 8;
  REQUIRE(!decodeB738LeverInput(encodeB738LeverInput(input)));
  input.changed = 1;
  input.positions.values[0] = 9;
  REQUIRE(!decodeB738LeverInput(encodeB738LeverInput(input)));
  input.positions = {{{1, 3, 89}}};
  REQUIRE(!decodeB738LeverInput(encodeB738LeverInput(input)));
  input.positions = {{{1, 2, 1001}}};
  REQUIRE(!decodeB738LeverInput(encodeB738LeverInput(input)));
}

TEST_CASE("737 lever gestures hold only the moved lever until the host acknowledges it") {
  xpt::session::B738LeverSync sync;
  const xpt::session::B738LeverSync::Time now{};
  const B738LeverPositions parked{{0, 2, 0}};
  const B738LeverPositions flapOne{{1, 2, 0}};
  sync.receive({parked, 0});
  sync.mirrored(parked, kB738AllLevers);
  sync.observe({{0, 2, 667}}, false, now);
  REQUIRE(!sync.nextInput(now));
  sync.mirrored(parked, kB738AllLevers);

  sync.observe(parked, true, now);
  sync.observe(flapOne, false, now + 10ms);
  const auto request = sync.nextInput(now + 10ms);
  REQUIRE(request);
  REQUIRE(request->changed == 1);
  REQUIRE(request->positions == flapOne);
  sync.sent(*request, now + 10ms);
  sync.receive({parked, 0});
  REQUIRE(sync.mirrorMask(now + 50ms) == 6);
  REQUIRE(sync.mirrorMask(now + 700ms) == kB738AllLevers);
  sync.receive({flapOne, request->request});
  REQUIRE(sync.mirrorMask(now + 100ms) == kB738AllLevers);
  sync.mirrored(flapOne, kB738AllLevers);
  sync.observe(flapOne, true, now + 100ms);
  REQUIRE(!sync.nextInput(now + 100ms));
}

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

TEST_CASE("a parked aircraft match pauses consent and extends the host invite once") {
  Pair pair;
  pair.invite();
  auto loading = pair.guest.loadAircraft(pair.time + 10s);
  REQUIRE(loading);
  REQUIRE(loading->verb == CockpitVerb::LoadingAircraft);
  REQUIRE(pair.guest.phase() == CockpitPhase::GuestLoading);
  REQUIRE(!pair.guest.receivingPose());
  REQUIRE(!pair.host.receive(*loading, pair.time + 11s));
  REQUIRE(!pair.host.receive(*loading, pair.time + 45s));
  REQUIRE(!pair.host.tick(pair.time + 60s));
  auto accepted = pair.guest.answer(true, pair.time + 60s);
  REQUIRE(accepted);
  REQUIRE(!pair.host.receive(*accepted, pair.time + 60s));
  REQUIRE(pair.host.phase() == CockpitPhase::HostPreparing);

  Pair stalled;
  stalled.invite();
  const auto stalledLoad = stalled.guest.loadAircraft(stalled.time + 10s);
  REQUIRE(stalledLoad);
  stalled.host.receive(*stalledLoad, stalled.time + 11s);
  stalled.host.receive(*stalledLoad, stalled.time + 50s);
  REQUIRE(stalled.host.tick(stalled.time + 102s));
  REQUIRE(stalled.guest.tick(stalled.time + 102s));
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
  systems.standbyRadios[2] = 1;  // X-Plane's unset NAV standby value.
  const auto withUnsetNav = decodeCockpitSystems(encodeCockpitSystems(systems));
  REQUIRE(withUnsetNav);
  REQUIRE(withUnsetNav->standbyRadios[2] == 0);
  encoded[8] = std::byte{0xff};
  REQUIRE(!decodeCockpitSystems(encoded));
}
