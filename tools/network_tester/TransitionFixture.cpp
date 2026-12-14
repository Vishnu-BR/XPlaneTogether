#include "TransitionFixture.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "networking/PeerTransport.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/NativeFlightPlanWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/SessionWire.hpp"
#include "protocol/StateCodec.hpp"
#include "session/CockpitLink.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <thread>

int transitionFixture(xpt::network::PeerTransport& peer, bool airborne) {
  using namespace std::chrono_literals;
  using namespace xpt::protocol;
  using namespace xpt::session;
  using xpt::network::Channel;
  using Clock = std::chrono::steady_clock;

  CockpitLink link;
  std::optional<AircraftState> reference;
  std::array<std::uint32_t, static_cast<std::size_t>(Channel::Count)> serials{};
  Clock::time_point referenceAt{}, activeAt{}, nextIdentity{}, nextPlan{};
  unsigned updates{};
  bool invited{}, left{};
  const auto mode = airborne ? EntryMode::Airborne : EntryMode::Parked;
  const auto identities = encodePilotIdentity({.name = "XPlaneTogether fixture", .callsign = "XPTTEST",
                                                .nativeFlightPlans = !airborne});
  constexpr auto plan = "I\n1100 Version\nCYCLE 2406\nADEP KPDX\nADES KHIO\nNUMENR 3\n"
                        "1 KPDX ADEP 31 45.5887 -122.5975\n1 KTTD DRCT 3500 45.5494 -122.4014\n"
                        "1 KHIO ADES 208 45.5404 -122.9498\n";

  const auto send = [&](Channel channel, Packet packet) {
    auto& serial = serials[static_cast<std::size_t>(channel)];
    packet.sequence = serial;
    if (peer.send(channel, encodePacket(packet))) ++serial;
  };
  const auto signal = [&](std::optional<CockpitSignal> message) {
    if (message) send(Channel::Session, encodeCockpitSignal(*message));
  };
  const auto hostPose = [&](Clock::time_point now) {
    auto pose = *reference;
    if (airborne) {
      constexpr double metersPerDegree = 111'320.0;
      const auto seconds = std::chrono::duration<double>(now - referenceAt).count();
      const auto latitudeRadians = pose.latitudeDeg * std::numbers::pi / 180.0;
      pose.latitudeDeg += seconds * pose.linearVelocityMps[2] / metersPerDegree;
      pose.longitudeDeg += seconds * pose.linearVelocityMps[0] / (metersPerDegree * std::cos(latitudeRadians));
    }
    return pose;
  };

  std::cout << "TRANSITION_FIXTURE_READY" << std::endl;
  const auto deadline = Clock::now() + 115s;
  while (Clock::now() < deadline && peer.stats().state == xpt::network::ConnectionState::Connected) {
    const auto now = Clock::now();
    for (int i = 0; i < 64; ++i) {
      const auto incoming = peer.receive();
      if (!incoming) break;
      if (incoming->channel != Channel::Session && incoming->channel != Channel::Position) continue;
      const auto packet = decodePacket(incoming->bytes);
      if (!packet) continue;
      if (packet->kind == MessageKind::Ping && packet->payload.empty()) {
        send(Channel::Session, {.kind = MessageKind::Pong, .monotonicNanos = packet->monotonicNanos});
      } else if (packet->kind == MessageKind::SessionControl) {
        if (const auto message = decodeCockpitSignal(*packet)) signal(link.receive(*message, now));
      } else if (packet->kind == MessageKind::AircraftState && activeAt == Clock::time_point{}) {
        auto pose = decodeAircraftState(packet->payload);
        if (!pose || pose->icaoType != "SF50" || !canJoinFlight(mode, *pose, *pose)) continue;
        reference = std::move(pose);
        referenceAt = now;
        reference->latitudeDeg += airborne ? 0.0015 : 0.00025;
        reference->linearVelocityMps[1] = 0;
      }
    }
    if (now >= nextIdentity) {
      send(Channel::Session, {.kind = MessageKind::Hello, .payload = identities});
      nextIdentity = now + 1s;
    }
    if (reference) {
      auto pose = hostPose(now);
      send(Channel::Position, {.kind = MessageKind::AircraftState, .payload = encodeAircraftState(pose)});
      if (++updates >= 8 && !invited) {
        invited = true;
        signal(link.invite(0x173721u, std::string(xpt::aircraft::kStockSf50Airframe), now, mode));
        std::cout << (airborne ? "AIRBORNE_FIXTURE_INVITED" : "ROUTE_FIXTURE_INVITED") << std::endl;
      }
      if (link.publishingPose()) {
        CockpitSnapshot snapshot;
        snapshot.pose = pose;
        snapshot.parkingBrake = airborne ? 0.0F : 1.0F;
        snapshot.radios = {123450, 124000, 11300, 11010, 1200};
        send(Channel::Snapshots, cockpitPacket(MessageKind::StateSnapshot, link.id(), link.epoch(),
                                                encodeCockpitSnapshot(snapshot)));
      }
      if (link.active() && activeAt == Clock::time_point{}) {
        activeAt = now;
        std::cout << "TRANSITION_FIXTURE_ACTIVE" << std::endl;
      }
      if (activeAt != Clock::time_point{} && !left && link.phase() == CockpitPhase::Independent) {
        left = true;
        std::cout << std::setprecision(12) << "TRANSITION_FIXTURE_LEFT " << pose.latitudeDeg << ' '
                  << pose.longitudeDeg << ' ' << pose.altitudeMslM << ' ' << pose.headingDeg << std::endl;
      }
    }
    if (!airborne && link.active() && now >= nextPlan) {
      const bool second = now - activeAt >= 7s;
      const NativeFlightPlan route{.document = plan,
          .destination = static_cast<std::uint8_t>(second ? 2 : 1), .destinationIdent = second ? "KHIO" : "KTTD",
          .destinationLatitude = second ? 45.5404F : 45.5494F, .destinationLongitude = second ? -122.9498F : -122.4014F};
      send(Channel::Navigation, cockpitPacket(MessageKind::NativePlanPrimary, link.id(), link.epoch(),
                                              encodeNativeFlightPlan(route)));
      nextPlan = now + 350ms;
    }
    signal(link.tick(now));
    std::this_thread::sleep_for(40ms);
  }
  return left ? 0 : 1;
}
