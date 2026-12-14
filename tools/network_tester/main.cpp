#include "CockpitFixture.hpp"
#include "TransitionFixture.hpp"
#include "networking/PeerTransport.hpp"
#include "networking/SeparateSession.hpp"
#include "protocol/CockpitWire.hpp"
#include "protocol/NativeFlightPlanWire.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <chrono>
#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string>
#include <thread>

using namespace std::chrono_literals;

namespace {
using Clock = std::chrono::steady_clock;

struct LinkProbe {
  std::uint32_t sent{};
  std::uint32_t received{};
  std::optional<xpt::network::AircraftDelivery> delivery;
};

LinkProbe measureLink(xpt::network::PeerTransport& peer, Clock::duration duration) {
  using namespace xpt::network;
  using namespace xpt::protocol;
  LinkProbe result;
  SequenceTracker incomingSequence;
  AircraftDeliveryMeter delivery;
  AircraftState testState;
  testState.icaoType = "C172";
  Packet frame{.kind = MessageKind::AircraftState, .payload = encodeAircraftState(testState)};
  constexpr auto period = std::chrono::microseconds(16'667);
  auto next = Clock::now();
  const auto end = next + duration;
  while (next < end) {
    const auto now = Clock::now();
    frame.sequence = result.sent;
    frame.monotonicNanos = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
    if (peer.send(Channel::Position, encodePacket(frame))) ++result.sent;
    while (auto message = peer.receive()) {
      if (message->channel != Channel::Position) continue;
      const auto packet = decodePacket(message->bytes);
      if (!packet || packet->kind != MessageKind::AircraftState || !decodeAircraftState(packet->payload) ||
          !incomingSequence.accept(packet->sequence)) continue;
      delivery.observe(packet->sequence, packet->monotonicNanos, message->receivedAt);
      ++result.received;
    }
    next = std::max(next + period, now + period / 2);
    std::this_thread::sleep_until(next);
  }
  result.delivery = delivery.sample(Clock::now());
  return result;
}

int selfTest() {
  xpt::network::PeerTransport host({});
  xpt::network::PeerTransport guest({});
  std::string error;
  auto invitation = host.createInvitation(10s, &error);
  if (!invitation) { std::cerr << "self-test offer failed: " << error << '\n'; return 1; }
  auto response = guest.acceptInvitation(*invitation, 10s, &error);
  if (!response) { std::cerr << "self-test answer failed: " << error << '\n'; return 1; }
  if (!host.acceptResponse(*response, &error)) { std::cerr << "self-test response failed: " << error << '\n'; return 1; }
  if (!host.waitConnected(10s) || !guest.waitConnected(10s)) { std::cerr << "self-test ICE connection failed\n"; return 1; }
  const std::array<std::byte, 4> ping{std::byte{0x58}, std::byte{0x50}, std::byte{0x54}, std::byte{0x31}};
  const auto deadline = std::chrono::steady_clock::now() + 3s;
  bool sent = false; bool guestReceived = false;
  while (std::chrono::steady_clock::now() < deadline) {
    if (!guestReceived) sent = host.send(xpt::network::Channel::Session, ping) || sent;
    if (auto message = guest.receive(); message && message->bytes == std::vector<std::byte>(ping.begin(), ping.end())) guestReceived = true;
    if (guestReceived) guest.send(xpt::network::Channel::Session, ping);
    if (auto message = host.receive(); guestReceived && message && message->bytes == std::vector<std::byte>(ping.begin(), ping.end())) {
      LinkProbe guestResult;
      std::jthread guestProbe([&] { guestResult = measureLink(guest, 2500ms); });
      const auto hostResult = measureLink(host, 2500ms);
      guestProbe.join();
      if (hostResult.received < 100 || guestResult.received < 100 || !hostResult.delivery || !guestResult.delivery) {
        std::cerr << "self-test sustained bidirectional traffic failed\n";
        return 1;
      }
      std::cout << "PASS local encrypted peer connection and sustained bidirectional traffic ("
                << hostResult.received << "/" << guestResult.received << " updates received)\n";
      return 0;
    }
    std::this_thread::sleep_for(20ms);
  }
  std::cerr << "self-test channel delivery failed (sent=" << sent << ")\n"; return 1;
}

template <typename Predicate>
bool until(std::chrono::seconds timeout, Predicate predicate) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  do {
    if (predicate()) return true;
    std::this_thread::sleep_for(15ms);
  } while (std::chrono::steady_clock::now() < deadline);
  return false;
}

int sessionSelfTest() {
  using namespace xpt::network;
  SeparateSession host({});
  SeparateSession guest({});
  host.setIdentity({"Test host", "XPT-H", 12404, true, false, true});
  guest.setIdentity({"Test guest", "XPT-G", 12404, true, false, true});
  if (!host.submit(SessionAction::Create) ||
      !until(10s, [&] { return host.view().phase == SessionPhase::AwaitingResponse; }) ||
      !guest.submit(SessionAction::Join, host.view().code) ||
      !until(10s, [&] { return !guest.view().code.empty(); })) {
    std::cerr << "Session offer/answer failed. " << host.view().error << ' ' << guest.view().error << '\n';
    return 1;
  }
  host.submit(SessionAction::ApplyResponse, "wrong clipboard text");
  if (!until(3s, [&] { return !host.view().error.empty() && host.view().phase == SessionPhase::AwaitingResponse; }) ||
      !host.submit(SessionAction::ApplyResponse, guest.view().code) ||
      !until(10s, [&] {
        return host.view().phase == SessionPhase::Connected && guest.view().phase == SessionPhase::Connected;
      })) {
    std::cerr << "Session handshake failed. " << host.view().error << ' ' << guest.view().error << '\n';
    return 1;
  }
  unsigned hostReceived = 0;
  unsigned guestReceived = 0;
  unsigned animationsReceived = 0;
  bool planReceived = false;
  xpt::protocol::NativeFlightPlan flightPlan;
  flightPlan.document = "I\n1100 Version\nCYCLE 2410\nADEP KPDX\nADES KSEA\nNUMENR 32\n";
  for (int i = 0; i < 32; ++i)
    flightPlan.document += "28 FIX" + std::to_string(i) + " DRCT 5500 45.6 -122.6\n";
  for (int tick = 0; tick < 120; ++tick) {
    xpt::protocol::AircraftState hostAircraft;
    hostAircraft.icaoType = "C172";
    hostAircraft.latitudeDeg = tick * 0.01;
    hostAircraft.animation.emplace().slats = 0.5F;
    auto guestAircraft = hostAircraft;
    guestAircraft.icaoType = "B738";
    host.publishAircraft(hostAircraft);
    guest.publishAircraft(guestAircraft);
    if (auto sample = host.receiveAircraft(); sample && sample->state.icaoType == "B738") ++hostReceived;
    if (auto sample = guest.receiveAircraft(); sample && sample->state.icaoType == "C172") {
      ++guestReceived;
      if (sample->state.animation && sample->state.animation->slats == 0.5F) ++animationsReceived;
    }
    if (tick % 35 == 0) {
      xpt::protocol::EnvironmentState environment;
      environment.clock = xpt::protocol::SimClock{30000.0F, 130};
      host.publishEnvironment({environment, std::chrono::steady_clock::now()});
    }
    if (tick == 45) {
      using namespace xpt::protocol;
      const auto plan = encodeNativeFlightPlan(flightPlan);
      if (plan.size() <= 544 || !host.sendCockpit(cockpitPacket(MessageKind::NativePlanPrimary, 93, 1, plan),
                                                  host.view().generation)) return 1;
    }
    if (auto message = guest.receiveCockpit(); message && message->packet.kind == xpt::protocol::MessageKind::NativePlanPrimary) {
      const auto payload = std::span<const std::byte>(message->packet.payload);
      const auto plan = xpt::protocol::decodeNativeFlightPlan(payload.subspan(4));
      planReceived = plan && xpt::protocol::cockpitId(payload) == 93 && plan->document == flightPlan.document;
    }
    std::this_thread::sleep_for(33ms);
  }
  const auto telemetry = guest.view();
  if (hostReceived < 90 || guestReceived < 90 || animationsReceived < 80 || !planReceived ||
      !telemetry.peer || telemetry.peer->callsign != "XPT-H" || !telemetry.delivery || !telemetry.lastPacket ||
      !telemetry.environment || !telemetry.environment->state.clock || telemetry.environment->state.clock->day != 130 ||
      !host.submit(SessionAction::Disconnect) ||
      !until(4s, [&] { return host.view().phase == SessionPhase::Idle; }) ||
      !until(10s, [&] { return guest.view().phase == SessionPhase::Failed; })) {
    std::cerr << "Flight session delivery or disconnect failed. Host received " << hostReceived
              << ", guest received " << guestReceived << '\n';
    return 1;
  }
  std::cout << "PASS session workers: invalid response rejected, host received " << hostReceived
            << ", guest received " << guestReceived << ", " << animationsReceived
            << " with animations, identity, environment and native flight plan delivered, disconnect detected by both peers\n";
  return 0;
}

int recoverySelfTest() {
  using namespace xpt::network;
  using namespace xpt::protocol;
  SeparateSession host({});
  PeerTransport guest({});
  if (!host.submit(SessionAction::Create) ||
      !until(5s, [&] { return host.view().phase == SessionPhase::AwaitingResponse; })) {
    std::cerr << "Recovery fixture could not start an invitation.\n";
    return 1;
  }
  auto response = guest.acceptInvitation(host.view().code, 5s);
  if (!response || !host.submit(SessionAction::ApplyResponse, *response) || !guest.waitConnected(5s)) {
    std::cerr << "Recovery fixture could not establish the direct session.\n";
    return 1;
  }
  std::uint32_t sequence{};
  std::uint64_t firstProbe{};
  unsigned replies{};
  bool resumeNotice{};
  const auto sendPong = [&](std::uint64_t probe) {
    const Packet pong{.kind = MessageKind::Pong, .sequence = sequence++, .monotonicNanos = probe};
    if (guest.send(Channel::Session, encodePacket(pong))) ++replies;
  };
  const auto pump = [&](bool respond) {
    while (auto incoming = guest.receive()) {
      if (incoming->channel != Channel::Session) continue;
      const auto packet = decodePacket(incoming->bytes);
      if (packet && packet->kind == MessageKind::ResumeSeparate && packet->payload.empty())
        resumeNotice = true;
      if (!packet || packet->kind != MessageKind::Ping) continue;
      if (!firstProbe) firstProbe = packet->monotonicNanos;
      if (respond) sendPong(packet->monotonicNanos);
    }
  };
  if (!until(5s, [&] { pump(true); return replies >= 4 && host.view().phase == SessionPhase::Connected; })) {
    std::cerr << "Recovery fixture did not establish a heartbeat.\n";
    return 1;
  }
  const auto generation = host.view().generation;
  if (!until(5s, [&] { pump(false); return host.view().phase == SessionPhase::Reconnecting; }) ||
      host.view().generation == generation) {
    std::cerr << "A silent peer did not enter the recovery state.\n";
    return 1;
  }
  sendPong(firstProbe);
  std::this_thread::sleep_for(250ms);
  if (host.view().phase != SessionPhase::Reconnecting ||
      !until(5s, [&] { pump(true); return resumeNotice && host.view().phase == SessionPhase::Connected; }) ||
      host.view().recoveries != 1) {
    std::cerr << "The same connection did not recover after a fresh heartbeat.\n";
    return 1;
  }
  const auto resumedGeneration = host.view().generation;
  const Packet remoteResume{.kind = MessageKind::ResumeSeparate, .sequence = sequence++};
  if (!guest.send(Channel::Session, encodePacket(remoteResume)) || !until(2s, [&] {
        return host.view().generation != resumedGeneration && host.view().phase == SessionPhase::Connected;
      })) {
    std::cerr << "A peer recovery notice did not clear the active flight generation.\n";
    return 1;
  }
  AircraftState aircraft;
  aircraft.icaoType = "C172";
  Packet frame{.kind = MessageKind::AircraftState, .payload = encodeAircraftState(aircraft)};
  if (!guest.send(Channel::Position, encodePacket(frame)) ||
      !until(2s, [&] { return host.receiveAircraft().has_value(); })) {
    std::cerr << "Separate Aircraft delivery did not resume after recovery.\n";
    return 1;
  }
  std::cout << "PASS direct recovery: stale reply ignored, both recovery notifications verified, aircraft delivery resumed\n";
  return 0;
}

// Provide moving traffic to a real X-Plane session using the production wire format.
int flightPeer(xpt::network::PeerTransport& peer) {
  using namespace xpt::protocol;
  using Clock = std::chrono::steady_clock;
  std::cout << "FLIGHT_PEER_READY" << std::endl;
  std::optional<AircraftState> reference;
  SequenceTracker remoteSequence;
  std::uint32_t received = 0;
  std::uint32_t sequence = 0;
  auto firstState = Clock::now();
  const auto deadline = firstState + 80s;
  while (Clock::now() < deadline) {
    const auto now = Clock::now();
    if (peer.stats().state != xpt::network::ConnectionState::Connected) break;
    while (auto message = peer.receive()) {
      if (message->channel != xpt::network::Channel::Position) continue;
      const auto packet = decodePacket(message->bytes);
      if (!packet || packet->kind != MessageKind::AircraftState) continue;
      auto aircraft = decodeAircraftState(packet->payload);
      if (!aircraft || !remoteSequence.accept(packet->sequence)) continue;
      if (!reference) {
        firstState = now;
        reference = std::move(aircraft);
        std::cout << "XPLANE_STATE_RECEIVED " << reference->icaoType << std::endl;
      }
      ++received;
    }
    if (reference) {
      constexpr double radians = std::numbers::pi / 180.0;
      const double heading = reference->headingDeg * radians;
      const double elapsed = std::chrono::duration<double>(now - firstState).count();
      const double across = 30.0 * std::sin(elapsed * 0.4);
      const double acrossSpeed = 12.0 * std::cos(elapsed * 0.4);
      AircraftState traffic;
      traffic.icaoType = "C172";
      traffic.headingDeg = reference->headingDeg;
      traffic.rollDeg = static_cast<float>(8.0 * std::sin(elapsed * 0.4));
      traffic.latitudeDeg = reference->latitudeDeg + (110.0 * std::cos(heading) - across * std::sin(heading)) / 111'320.0;
      traffic.longitudeDeg = std::remainder(reference->longitudeDeg + (110.0 * std::sin(heading) + across * std::cos(heading)) /
          (111'320.0 * std::max(0.01, std::cos(reference->latitudeDeg * radians))), 360.0);
      traffic.altitudeMslM = reference->altitudeMslM + 4.0;
      traffic.linearVelocityMps = {static_cast<float>(acrossSpeed * std::cos(heading)), 0,
                                   static_cast<float>(-acrossSpeed * std::sin(heading))};
      traffic.lightBits = 16;
      Packet packet;
      packet.kind = MessageKind::AircraftState;
      packet.sequence = sequence++;
      packet.payload = encodeAircraftState(traffic);
      peer.send(xpt::network::Channel::Position, encodePacket(packet));
      if (sequence == 30) std::cout << "FLIGHT_TRAFFIC_STREAMING" << std::endl;
    }
    std::this_thread::sleep_for(33ms);
  }
  std::cout << "flight_states_received=" << received << " flight_states_sent=" << sequence << std::endl;
  return received >= 30 && sequence >= 30 ? 0 : 1;
}
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "self-test") return selfTest();
  if (argc == 2 && std::string(argv[1]) == "session-self-test") return sessionSelfTest();
  if (argc == 2 && std::string(argv[1]) == "recovery-self-test") return recoverySelfTest();
  const std::string role = argc >= 2 ? argv[1] : "";
  const bool host = role == "host" || role == "flight-host";
  const bool lan = argc == 3 && std::string_view(argv[2]) == "--lan" && (role == "host" || role == "join");
  const bool flight = role == "flight-host" || role == "flight-join";
  const bool cockpitClimb = role == "cockpit-host-climb";
  const bool cockpitAvionics = role == "cockpit-host-avionics" || role == "cockpit-guest-avionics";
  const bool cockpitB738 = role == "cockpit-host-b738" || role == "cockpit-guest-b738";
  const bool cockpitSf50 = role == "cockpit-host-sf50" || role == "cockpit-guest-sf50";
  const bool transition = role == "transition-plan" || role == "transition-airborne";
  const bool cockpit = role == "cockpit-host" || role == "cockpit-guest" || cockpitClimb ||
                       cockpitAvionics || cockpitB738 || cockpitSf50;
  if ((!lan && argc != 2) || (!host && role != "join" && role != "flight-join" && !cockpit && !transition)) {
    std::cerr << "Usage: XPlaneTogether-NetworkTester host|join|self-test|session-self-test|recovery-self-test|flight-host|flight-join\n"
              << "Pass --lan with host or join to use only local ICE candidates.\n"
              << "Fixture roles: cockpit-host|cockpit-guest|cockpit-host-climb|cockpit-host-avionics|cockpit-guest-avionics"
                 "|cockpit-host-b738|cockpit-guest-b738|cockpit-host-sf50|cockpit-guest-sf50"
                 "|transition-plan|transition-airborne\n";
    return 2;
  }
  xpt::network::PeerTransport peer((lan || flight || cockpit || transition) ? std::vector<std::string>{}
                                        : std::vector<std::string>{"stun:stun.l.google.com:19302"});
  std::string error;
  if (host) {
    auto invitation = peer.createInvitation(20s, &error); if (!invitation) { std::cerr << error << '\n'; return 1; }
    std::cout << "INVITATION\n" << *invitation << "\n\nPaste response: " << std::flush;
    std::string response;
    std::getline(std::cin, response);
    std::cout << '\n';
    if (!peer.acceptResponse(response, &error)) { std::cerr << error << '\n'; return 1; }
  } else {
    std::cout << "Paste invitation: " << std::flush; std::string invitation; std::getline(std::cin, invitation);
    auto response = peer.acceptInvitation(invitation, 20s, &error); if (!response) { std::cerr << error << '\n'; return 1; }
    std::cout << "RESPONSE\n" << *response << std::endl;
  }
  if (!peer.waitConnected((flight || cockpit || transition) ? 120s : 30s)) { std::cerr << "Direct ICE connection failed. Check CGNAT/firewall/IPv6 availability. No TURN relay was attempted.\n"; return 1; }
  if (flight) return flightPeer(peer);
  if (transition) return transitionFixture(peer, role == "transition-airborne");
  if (cockpit) return cockpitFixture(peer, {.hostsCockpit = role.starts_with("cockpit-host"),
                                            .climb = cockpitClimb, .avionics = cockpitAvionics,
                                            .b738 = cockpitB738, .sf50 = cockpitSf50});
  std::cout << "Direct encrypted WebRTC connection established. Sending 60 Hz traffic for 10 seconds...\n";
  const auto traffic = measureLink(peer, 10s);
  const auto stats = peer.stats();
  using xpt::network::AddressFamily;
  const auto family = stats.addressFamily == AddressFamily::Ipv4 ? "IPv4" :
                      stats.addressFamily == AddressFamily::Ipv6 ? "IPv6" : "unknown";
  std::cout << "family=" << family << " sent_packets=" << traffic.sent << " received_packets=" << traffic.received
            << " bytes_sent=" << stats.bytesSent << " bytes_received=" << stats.bytesReceived;
  if (stats.rtt) std::cout << " rtt_ms=" << stats.rtt->count();
  if (traffic.delivery) {
    std::cout << std::fixed << std::setprecision(2) << " receive_hz=" << traffic.delivery->updatesHz
              << " sequence_gaps_pct=" << traffic.delivery->gapPercent << " jitter_ms=" << traffic.delivery->jitterMs;
  }
  std::cout << " local=" << stats.localAddress << " remote=" << stats.remoteAddress << '\n';
  if (traffic.sent < 30 || traffic.received < 30) {
    std::cerr << "Direct connection opened, but it did not sustain bidirectional packet delivery.\n";
    return 1;
  }
  return 0;
}
