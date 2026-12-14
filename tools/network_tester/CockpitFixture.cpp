#include "CockpitFixture.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "networking/PeerTransport.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"
#include "session/CockpitLink.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <thread>

int cockpitFixture(xpt::network::PeerTransport& peer, CockpitFixtureOptions options) {
  using namespace std::chrono_literals;
  using namespace xpt::protocol;
  using xpt::network::Channel;
  using xpt::session::CockpitLink;
  using Phase = xpt::session::CockpitPhase;
  using Clock = std::chrono::steady_clock;
  const std::string_view aircraftType = options.b738 ? "B738" : "C172";
  const std::string_view airframe = options.b738 ? xpt::aircraft::kStockB738Airframe :
                                                   "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf";
  CockpitLink link;
  std::optional<AircraftState> parked;
  std::optional<B738PanelSnapshot> firstB738Panel;
  std::array<std::uint32_t, 5> sequence{};
  bool wasActive = false;
  bool reportedLeave = false;
  bool receivedSystems = false;
  bool reportedSystems = false;
  bool triedPitot = false;
  bool sentAvionics = false;
  bool ownershipReported = false;
  bool requestedInvite = false;
  bool sentB738Commands = false;
  Clock::time_point activeSince{};
  constexpr std::array avionicsCommands{CockpitCommand::Com1FineUp833, CockpitCommand::Nav2FineUp,
      CockpitCommand::TransponderStandby, CockpitCommand::TransponderClear, CockpitCommand::TransponderDigit4,
      CockpitCommand::TransponderDigit6, CockpitCommand::TransponderDigit2, CockpitCommand::TransponderDigit5};
  std::size_t receivedAvionics = 0;

  const auto transmit = [&](Channel channel, Packet packet) {
    packet.sequence = sequence[static_cast<std::size_t>(channel)]++;
    peer.send(channel, encodePacket(packet));
  };
  const auto signal = [&](std::optional<CockpitSignal> message) {
    if (message) transmit(Channel::Session, encodeCockpitSignal(*message));
  };
  const auto command = [&](CockpitCommand input) {
    const std::array body{static_cast<std::byte>(input)};
    transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::CockpitCommand, link.id(), link.epoch(), body));
  };
  std::cout << "COCKPIT_FIXTURE_READY" << std::endl;
  const auto deadline = Clock::now() + 100s;
  unsigned separateUpdates = 0;
  while (Clock::now() < deadline && peer.stats().state == xpt::network::ConnectionState::Connected) {
    const auto now = Clock::now();
    for (int i = 0; i < 64; ++i) {
      auto incoming = peer.receive();
      if (!incoming) break;
      auto packet = decodePacket(incoming->bytes);
      if (!packet) continue;
      if (packet->kind == MessageKind::AircraftState && !parked) {
        auto pose = decodeAircraftState(packet->payload);
        if (pose && pose->icaoType == aircraftType && pose->onGround) {
          parked = std::move(pose);
          parked->latitudeDeg += 0.00025;
          parked->linearVelocityMps = {};
          std::cout << "PARKED_" << aircraftType << "_RECEIVED" << std::endl;
        }
      } else if (packet->kind == MessageKind::SessionControl) {
        auto message = decodeCockpitSignal(*packet);
        if (!message) continue;
        signal(link.receive(*message, now));
        if (link.phase() == Phase::InviteReceived && !options.hostsCockpit) signal(link.answer(true, now));
        if (link.phase() == Phase::Guest && link.transferPending()) signal(link.transferAction(now));
      } else if (packet->kind == MessageKind::StateSnapshot && link.phase() == Phase::GuestPreparing &&
                 cockpitId(packet->payload) == link.id() &&
                 decodeCockpitSnapshot(std::span<const std::byte>(packet->payload).subspan(4))) {
        signal(link.guestReady(now));
      } else if (packet->kind == MessageKind::SystemsSnapshot && !receivedSystems &&
                 link.phase() == Phase::Guest && cockpitId(packet->payload) == link.id() &&
                 packet->ownershipEpoch == link.epoch() &&
                 decodeCockpitSystems(std::span<const std::byte>(packet->payload).subspan(4))) {
        receivedSystems = true;
      } else if (options.b738 && !firstB738Panel && link.phase() == Phase::Guest &&
                 packet->kind == MessageKind::B738PanelSnapshot && cockpitId(packet->payload) == link.id() &&
                 packet->ownershipEpoch == link.epoch()) {
        firstB738Panel = decodeB738Panel(std::span<const std::byte>(packet->payload).subspan(4));
      } else if (options.avionics && link.phase() == Phase::Host && packet->kind == MessageKind::CockpitCommand &&
                 cockpitId(packet->payload) == link.id() && packet->ownershipEpoch == link.epoch()) {
        const auto input = decodeCockpitCommand(std::span<const std::byte>(packet->payload).subspan(4));
        if (receivedAvionics < avionicsCommands.size() && input == avionicsCommands[receivedAvionics]) {
          ++receivedAvionics;
          if (receivedAvionics == avionicsCommands.size()) std::cout << "COPILOT_AVIONICS_RECEIVED" << std::endl;
        }
      }
    }
    if (link.active() && !wasActive) {
      activeSince = now;
      wasActive = true;
      std::cout << "COCKPIT_FIXTURE_ACTIVE" << std::endl;
    }
    if (receivedSystems && !reportedSystems) {
      reportedSystems = true;
      std::cout << "COCKPIT_SYSTEMS_RECEIVED" << std::endl;
    }
    if (link.guestFlying() && !ownershipReported) {
      ownershipReported = true;
      std::cout << "COCKPIT_FIXTURE_CONTROLS" << std::endl;
      command(CockpitCommand::FlapsDown);
    }
    if (reportedSystems && !options.b738 && !triedPitot && link.phase() == Phase::Guest && now - activeSince >= 250ms) {
      triedPitot = true;
      command(CockpitCommand::PitotHeatToggle);
    }
    if (options.avionics && reportedSystems && !sentAvionics && link.phase() == Phase::Guest && now - activeSince >= 750ms) {
      sentAvionics = true;
      for (const auto input : avionicsCommands) command(input);
    }
    if (firstB738Panel && !sentB738Commands && link.phase() == Phase::Guest && now - activeSince >= 750ms) {
      sentB738Commands = true;
      command(firstB738Panel->positionLights < 1 ? CockpitCommand::B738PositionLightsUp : CockpitCommand::B738PositionLightsDown);
      command(firstB738Panel->taxiLights < 2 ? CockpitCommand::B738TaxiLightsDown : CockpitCommand::B738TaxiLightsUp);
      command(CockpitCommand::B738McpSpeedUp);
      std::cout << "B738_PANEL_COMMANDS_SENT" << std::endl;
    }
    if (wasActive && link.phase() == Phase::Independent && !reportedLeave) {
      std::cout << "COCKPIT_FIXTURE_LEFT" << std::endl;
      reportedLeave = true;
    }
    if (parked && !link.receivingPose()) {
      Packet packet;
      packet.kind = MessageKind::AircraftState;
      packet.payload = encodeAircraftState(*parked);
      transmit(Channel::Position, std::move(packet));
      ++separateUpdates;
    }
    if (options.hostsCockpit && separateUpdates >= 15 && !requestedInvite) {
      requestedInvite = true;
      signal(link.invite(0x173721u, std::string(airframe), now));
      std::cout << "COCKPIT_FIXTURE_INVITED" << std::endl;
    }
    if (parked && link.publishingPose()) {
      CockpitSnapshot snapshot;
      snapshot.pose = *parked;
      if (wasActive) {
        const double elapsed = std::chrono::duration<double>(now - activeSince).count();
        snapshot.pose.latitudeDeg += 0.00008 * std::sin(elapsed);
        if (options.climb && elapsed > 3.0) {
          const double climbingSeconds = std::min(elapsed - 3.0, 10.0);
          snapshot.pose.latitudeDeg = parked->latitudeDeg + 0.00008 * std::sin(3.0) +
                                      35.0 * (elapsed - 3.0) / 111'320.0;
          snapshot.pose.altitudeMslM += climbingSeconds * 5.0;
          snapshot.pose.pitchDeg = 6;
          snapshot.pose.onGround = false;
          snapshot.pose.linearVelocityMps = {0, climbingSeconds < 10.0 ? 5.0F : 0.0F, 35.0F};
          snapshot.indicatedAirspeed = 68;
          snapshot.trueAirspeed = 35;
          snapshot.verticalSpeedFpm = climbingSeconds < 10.0 ? 984.0F : 0.0F;
        }
      }
      snapshot.parkingBrake = snapshot.pose.onGround ? 1.0F : 0.0F;
      snapshot.mixture = 1.0F;
      snapshot.radios = {123450, 124000, 11300, 11010, 1200};
      if (receivedAvionics == avionicsCommands.size()) snapshot.radios[4] = 4625;
      transmit(Channel::Snapshots, cockpitPacket(MessageKind::StateSnapshot, link.id(), link.epoch(),
                                                 encodeCockpitSnapshot(snapshot)));
    }
    if (link.phase() == Phase::Host) {
      CockpitSystems systems;
      systems.standbyRadios = {122800, 123900, 11150, 11520};
      if (receivedAvionics >= 1) systems.standbyRadios[0] = 122805;
      if (receivedAvionics >= 2) systems.standbyRadios[3] = 11525;
      systems.headingBugDeg = 88;
      systems.altitudeTargetFt = 4200;
      systems.verticalSpeedTargetFpm = 600;
      systems.barometerInHg = 30.14F;
      systems.switches = 2;
      systems.fuelSelector = 4;
      systems.transponderMode = receivedAvionics >= 3 ? 1 : 3;
      transmit(Channel::Snapshots, cockpitPacket(MessageKind::SystemsSnapshot, link.id(), link.epoch(),
                                                 encodeCockpitSystems(systems)));
      if (options.b738) {
        B738PanelSnapshot panel;
        panel.selectedSpeed = 210;
        panel.speedbrakeLever = 0.0889F;
        panel.landingLights = {1, 0, 1, 0};
        panel.positionLights = 1;
        panel.taxiLights = 1;
        panel.parkingValve = true;
        panel.transponderSelector = 4;
        transmit(Channel::Snapshots, cockpitPacket(MessageKind::B738PanelSnapshot, link.id(), link.epoch(),
                                                   encodeB738Panel(panel)));
      }
    }
    if (link.phase() == Phase::Guest && link.guestFlying()) {
      FlightControls controls;
      controls.pitch = 0.22F;
      controls.mixtures.fill(1.0F);
      transmit(Channel::FlightControls, cockpitPacket(MessageKind::FlightControls, link.id(), link.epoch(),
                                                      encodeFlightControls(controls)));
    }
    signal(link.tick(now));
    std::this_thread::sleep_for(40ms);
  }
  return wasActive ? 0 : 1;
}
