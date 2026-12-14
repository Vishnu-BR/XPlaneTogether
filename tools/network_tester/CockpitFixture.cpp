#include "CockpitFixture.hpp"

#include "networking/PeerTransport.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"
#include "session/CockpitLink.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <thread>

int cockpitFixture(xpt::network::PeerTransport& peer, bool hostsCockpit, bool climb) {
  using namespace std::chrono_literals;
  using namespace xpt::protocol;
  using xpt::network::Channel;
  using xpt::session::CockpitLink;
  using Phase = xpt::session::CockpitPhase;
  using Clock = std::chrono::steady_clock;
  CockpitLink link;
  std::optional<AircraftState> parked;
  std::array<std::uint32_t, 5> sequence{};
  bool wasActive = false;
  bool reportedLeave = false;
  bool receivedSystems = false;
  bool reportedSystems = false;
  bool triedPitot = false;
  bool ownershipReported = false;
  bool requestedInvite = false;
  Clock::time_point activeSince{};

  const auto transmit = [&](Channel channel, Packet packet) {
    packet.sequence = sequence[static_cast<std::size_t>(channel)]++;
    peer.send(channel, encodePacket(packet));
  };
  const auto signal = [&](std::optional<CockpitSignal> message) {
    if (message) transmit(Channel::Session, encodeCockpitSignal(*message));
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
        if (pose && pose->icaoType == "C172" && pose->onGround) {
          parked = std::move(pose);
          parked->latitudeDeg += 0.00025;
          parked->linearVelocityMps = {};
          std::cout << "PARKED_C172_RECEIVED" << std::endl;
        }
      } else if (packet->kind == MessageKind::SessionControl) {
        auto message = decodeCockpitSignal(*packet);
        if (!message) continue;
        signal(link.receive(*message, now));
        if (link.phase() == Phase::InviteReceived && !hostsCockpit) signal(link.answer(true, now));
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
      const std::array body{static_cast<std::byte>(CockpitCommand::FlapsDown)};
      transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::CockpitCommand, link.id(), link.epoch(), body));
    }
    if (reportedSystems && !triedPitot && link.phase() == Phase::Guest && now - activeSince >= 250ms) {
      triedPitot = true;
      const std::array body{static_cast<std::byte>(CockpitCommand::PitotHeatToggle)};
      transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::CockpitCommand, link.id(), link.epoch(), body));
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
    if (hostsCockpit && separateUpdates >= 15 && !requestedInvite) {
      requestedInvite = true;
      signal(link.invite(0x173721u, "Aircraft/Laminar Research/Cessna 172 SP/Cessna_172SP.acf", now));
      std::cout << "COCKPIT_FIXTURE_INVITED" << std::endl;
    }
    if (parked && link.publishingPose()) {
      CockpitSnapshot snapshot;
      snapshot.pose = *parked;
      if (wasActive) {
        const double elapsed = std::chrono::duration<double>(now - activeSince).count();
        snapshot.pose.latitudeDeg += 0.00008 * std::sin(elapsed);
        if (climb && elapsed > 3.0) {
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
      transmit(Channel::Snapshots, cockpitPacket(MessageKind::StateSnapshot, link.id(), link.epoch(),
                                                 encodeCockpitSnapshot(snapshot)));
    }
    if (link.phase() == Phase::Host) {
      CockpitSystems systems;
      systems.standbyRadios = {122800, 123900, 11150, 11520};
      systems.headingBugDeg = 88;
      systems.altitudeTargetFt = 4200;
      systems.verticalSpeedTargetFpm = 600;
      systems.barometerInHg = 30.14F;
      systems.switches = 2;
      systems.fuelSelector = 4;
      systems.transponderMode = 3;
      transmit(Channel::Snapshots, cockpitPacket(MessageKind::SystemsSnapshot, link.id(), link.epoch(),
                                                 encodeCockpitSystems(systems)));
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
