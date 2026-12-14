#include "CockpitFixture.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "networking/PeerTransport.hpp"
#include "protocol/B738AvionicsWire.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/Sf50Wire.hpp"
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
  const std::string_view aircraftType = options.b738 ? "B738" : options.sf50 ? "SF50" : "C172";
  const std::string_view airframe = options.b738 ? xpt::aircraft::kStockB738Airframe :
                                  options.sf50 ? xpt::aircraft::kStockSf50Airframe : xpt::aircraft::kStockC172SpAirframe;
  CockpitLink link;
  std::optional<AircraftState> parked;
  std::optional<B738PanelSnapshot> firstB738Panel;
  std::optional<B738OverheadSnapshot> originalB738Overhead, latestB738Overhead;
  std::array<bool, 2> cduReceived{}, cduKeysReceived{};
  std::optional<Sf50Systems> firstSf50Panel;
  std::array<std::uint32_t, static_cast<std::size_t>(Channel::Count)> sequence{};
  bool wasActive = false;
  bool reportedLeave = false;
  bool receivedSystems = false;
  bool reportedSystems = false;
  bool triedPitot = false;
  bool sentAvionics = false;
  bool ownershipReported = false;
  bool requestedInvite = false;
  bool sentB738Commands = false;
  bool sentB738Overhead = false;
  bool restoredB738Overhead = false;
  bool reportedB738Overhead = false;
  bool passedB738Overhead = false;
  bool reportedB738Detailed = false;
  bool sentSf50Commands = false;
  bool receivedSf50Pfd = false;
  bool receivedSf50Mfd = false;
  bool reportedSf50Avionics = false;
  Clock::time_point activeSince{};
  Clock::time_point b738OverheadSentAt{};
  constexpr auto battery2 = static_cast<std::size_t>(Sf50Switch::Battery2);
  constexpr auto fan = static_cast<std::size_t>(Sf50Switch::Fan);
  constexpr auto gpsAction = [](std::string_view key) {
    return static_cast<std::uint8_t>(std::ranges::find(kSf50GpsKeys, key) - kSf50GpsKeys.begin());
  };
  struct OverheadTest {
    B738Switch control;
    B738Button on;
    B738Button off;
  };
  constexpr std::array overheadTests{
      OverheadTest{B738Switch::BusTransfer, B738Button::BusTransferOn, B738Button::BusTransferOff},
      OverheadTest{B738Switch::ElectricHydraulicLeft, B738Button::ElectricHydraulicLeftOn, B738Button::ElectricHydraulicLeftOff},
      OverheadTest{B738Switch::ApuBleed, B738Button::ApuBleedOn, B738Button::ApuBleedOff},
      OverheadTest{B738Switch::WindowHeat1, B738Button::WindowHeat1On, B738Button::WindowHeat1Off}};
  constexpr auto fuelPump = static_cast<std::size_t>(B738Switch::FuelPumpLeft);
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
  const auto changeB738Overhead = [&](bool restore) {
    for (const auto& test : overheadTests) {
      const auto initial = originalB738Overhead->switches[static_cast<std::size_t>(test.control)];
      const bool target = restore ? initial == 1 : initial == 0;
      const auto body = encodeB738SystemsInput({B738InputKind::Button, static_cast<std::uint8_t>(target ? test.on : test.off), 0});
      transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::B738SystemsInput, link.id(), link.epoch(), body));
    }
    const auto initial = originalB738Overhead->switches[fuelPump];
    const auto target = static_cast<std::uint8_t>(restore ? initial : 1 - initial);
    const auto body = encodeB738SystemsInput({B738InputKind::FuelPump, 0, target});
    transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::B738SystemsInput, link.id(), link.epoch(), body));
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
      } else if (options.b738 && link.phase() == Phase::Guest && cockpitId(packet->payload) == link.id() &&
                 packet->ownershipEpoch == link.epoch()) {
        const auto body = std::span<const std::byte>(packet->payload).subspan(4);
        if (packet->kind == MessageKind::B738OverheadSnapshot) {
          latestB738Overhead = decodeB738Overhead(body);
          if (!originalB738Overhead) originalB738Overhead = latestB738Overhead;
        } else if (packet->kind == MessageKind::B738Cdu1Snapshot || packet->kind == MessageKind::B738Cdu2Snapshot) {
          const auto unit = packet->kind == MessageKind::B738Cdu1Snapshot ? 0 : 1;
          if (auto screen = decodeB738Cdu(body))
            cduReceived[unit] |= std::ranges::any_of(screen->rows, [](const auto& row) {
              return std::ranges::any_of(row, [](char cell) { return cell != ' '; });
            });
        }
      } else if (options.b738 && link.phase() == Phase::Host && packet->kind == MessageKind::B738SystemsInput &&
                 cockpitId(packet->payload) == link.id() && packet->ownershipEpoch == link.epoch()) {
        const auto body = std::span<const std::byte>(packet->payload).subspan(4);
        if (auto input = decodeB738SystemsInput(body); input && input->kind == B738InputKind::CduKey &&
            kB738CduKeys[input->index] == "index") cduKeysReceived[input->value] = true;
      } else if (options.sf50 && !firstSf50Panel && link.phase() == Phase::Guest &&
                 packet->kind == MessageKind::Sf50SystemsSnapshot && cockpitId(packet->payload) == link.id() &&
                 packet->ownershipEpoch == link.epoch()) {
        firstSf50Panel = decodeSf50Systems(std::span<const std::byte>(packet->payload).subspan(4));
      } else if (options.sf50 && link.phase() == Phase::Host && packet->kind == MessageKind::Sf50Input &&
                 cockpitId(packet->payload) == link.id() && packet->ownershipEpoch == link.epoch()) {
        if (auto input = decodeSf50Input(std::span<const std::byte>(packet->payload).subspan(4))) {
          receivedSf50Pfd |= input->panel == 1 && input->action == gpsAction("com_inner_up");
          receivedSf50Mfd |= input->panel == 2 && input->action == gpsAction("fpl");
        }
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
    if (reportedSystems && !options.b738 && !options.sf50 && !triedPitot && link.phase() == Phase::Guest &&
        now - activeSince >= 250ms) {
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
    if (link.phase() == Phase::Guest && originalB738Overhead && latestB738Overhead && !reportedB738Overhead) {
      if (!sentB738Overhead && now - activeSince >= 2s && originalB738Overhead->switches[fuelPump] < 2 &&
          std::ranges::all_of(overheadTests, [&](const auto& test) {
            return originalB738Overhead->switches[static_cast<std::size_t>(test.control)] < 2;
          })) {
        sentB738Overhead = true;
        b738OverheadSentAt = now;
        changeB738Overhead(false);
      }
      if (sentB738Overhead) {
        const auto expected = [&](std::size_t slot) {
          const auto initial = originalB738Overhead->switches[slot];
          return latestB738Overhead->switches[slot] == (restoredB738Overhead ? initial : 1 - initial);
        };
        const bool matches = expected(fuelPump) && std::ranges::all_of(overheadTests, [&](const auto& test) {
          return expected(static_cast<std::size_t>(test.control));
        });
        if (!restoredB738Overhead && (matches || now - b738OverheadSentAt >= 4s)) {
          passedB738Overhead = matches;
          if (!matches) {
            std::cout << "737 overhead mismatches (switch index):";
            for (const auto& test : overheadTests) {
              if (!expected(static_cast<std::size_t>(test.control))) std::cout << ' ' << static_cast<int>(test.control);
            }
            if (!expected(fuelPump)) std::cout << ' ' << fuelPump;
            std::cout << std::endl;
          }
          restoredB738Overhead = true;
          changeB738Overhead(true);
        } else if (restoredB738Overhead && matches) {
          reportedB738Overhead = true;
        }
      }
    }
    if (!reportedB738Detailed && reportedB738Overhead && passedB738Overhead && cduReceived[0] && cduReceived[1]) {
      reportedB738Detailed = true;
      std::cout << "B738_OVERHEAD_AND_CDU_OK" << std::endl;
    }
    if (!reportedB738Detailed && cduKeysReceived[0] && cduKeysReceived[1]) {
      reportedB738Detailed = true;
      std::cout << "B738_CDU_KEYS_RECEIVED" << std::endl;
    }
    if (firstSf50Panel && !sentSf50Commands && link.phase() == Phase::Guest && now - activeSince >= 750ms) {
      sentSf50Commands = true;
      for (const auto action : {Sf50Panel::Battery2, firstSf50Panel->positions[fan] == 2 ? Sf50Panel::FanDown : Sf50Panel::FanUp}) {
        const auto body = encodeSf50Input({0, static_cast<std::uint8_t>(action)});
        transmit(Channel::CockpitCommands, cockpitPacket(MessageKind::Sf50Input, link.id(), link.epoch(), body));
      }
      std::cout << "SF50_PANEL_COMMANDS_SENT" << std::endl;
    }
    if (receivedSf50Pfd && receivedSf50Mfd && !reportedSf50Avionics) {
      reportedSf50Avionics = true;
      std::cout << "SF50_AVIONICS_RECEIVED" << std::endl;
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
      if (receivedSf50Pfd) systems.standbyRadios[0] = 122805;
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
        B738OverheadSnapshot overhead;
        overhead.mcpLights = 1u << 15;
        transmit(Channel::Snapshots, cockpitPacket(MessageKind::B738OverheadSnapshot, link.id(), link.epoch(),
                                                   encodeB738Overhead(overhead)));
      }
      if (options.sf50) {
        Sf50Systems sf50;
        sf50.positions[battery2] = 1;
        sf50.positions[fan] = 2;
        transmit(Channel::Snapshots, cockpitPacket(MessageKind::Sf50SystemsSnapshot, link.id(), link.epoch(),
                                                   encodeSf50Systems(sf50)));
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
