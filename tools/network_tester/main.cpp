#include "CockpitFixture.hpp"
#include "networking/PeerTransport.hpp"
#include "networking/SeparateSession.hpp"
#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <chrono>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <numbers>
#include <string>
#include <thread>

using namespace std::chrono_literals;

namespace {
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
      std::cout << "PASS local encrypted peer connection and bidirectional message delivery\n"; return 0;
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
  for (int tick = 0; tick < 120; ++tick) {
    xpt::protocol::AircraftState hostAircraft;
    hostAircraft.icaoType = "C172";
    hostAircraft.latitudeDeg = tick * 0.01;
    auto guestAircraft = hostAircraft;
    guestAircraft.icaoType = "B738";
    host.publishAircraft(hostAircraft);
    guest.publishAircraft(guestAircraft);
    if (auto sample = host.receiveAircraft(); sample && sample->state.icaoType == "B738") ++hostReceived;
    if (auto sample = guest.receiveAircraft(); sample && sample->state.icaoType == "C172") ++guestReceived;
    std::this_thread::sleep_for(33ms);
  }
  if (hostReceived < 90 || guestReceived < 90 ||
      !host.submit(SessionAction::Disconnect) ||
      !until(4s, [&] { return host.view().phase == SessionPhase::Idle; }) ||
      !until(10s, [&] { return guest.view().phase == SessionPhase::Failed; })) {
    std::cerr << "Flight session delivery or disconnect failed. Host received " << hostReceived
              << ", guest received " << guestReceived << '\n';
    return 1;
  }
  std::cout << "PASS session workers: invalid response rejected, host received " << hostReceived
            << ", guest received " << guestReceived << ", disconnect detected by both peers\n";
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
  const std::string role = argc == 2 ? argv[1] : "";
  const bool host = role == "host" || role == "flight-host";
  const bool flight = role == "flight-host" || role == "flight-join";
  const bool cockpitClimb = role == "cockpit-host-climb";
  const bool cockpitAvionics = role == "cockpit-host-avionics" || role == "cockpit-guest-avionics";
  const bool cockpitB738 = role == "cockpit-host-b738" || role == "cockpit-guest-b738";
  const bool cockpit = role == "cockpit-host" || role == "cockpit-guest" || cockpitClimb || cockpitAvionics || cockpitB738;
  if (!host && role != "join" && role != "flight-join" && !cockpit) {
    std::cerr << "Usage: XPlaneTogether-NetworkTester host|join|self-test|session-self-test|flight-host|flight-join\n"
              << "Fixture roles: cockpit-host|cockpit-guest|cockpit-host-climb|cockpit-host-avionics|cockpit-guest-avionics"
                 "|cockpit-host-b738|cockpit-guest-b738\n";
    return 2;
  }
  xpt::network::PeerTransport peer((flight || cockpit) ? std::vector<std::string>{}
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
  if (!peer.waitConnected((flight || cockpit) ? 120s : 30s)) { std::cerr << "Direct ICE connection failed. Check CGNAT/firewall/IPv6 availability. No TURN relay was attempted.\n"; return 1; }
  if (flight) return flightPeer(peer);
  if (cockpit) return cockpitFixture(peer, {.hostsCockpit = role.starts_with("cockpit-host"),
                                            .climb = cockpitClimb, .avionics = cockpitAvionics, .b738 = cockpitB738});
  std::cout << "Direct encrypted WebRTC connection established. Sending 60 Hz traffic for 10 seconds...\n";
  std::array<std::byte, 128> payload{}; std::uint64_t sent = 0;
  const auto until = std::chrono::steady_clock::now() + 10s;
  while (std::chrono::steady_clock::now() < until) {
    if (peer.send(xpt::network::Channel::Position, payload)) ++sent;
    while (auto message = peer.receive()) { (void)message; }
    std::this_thread::sleep_for(16ms);
  }
  const auto stats = peer.stats();
  std::cout << "sent_packets=" << sent << " bytes_sent=" << stats.bytesSent << " bytes_received=" << stats.bytesReceived;
  if (stats.rtt) std::cout << " rtt_ms=" << stats.rtt->count();
  std::cout << " local=" << stats.localAddress << " remote=" << stats.remoteAddress << '\n';
  return 0;
}
