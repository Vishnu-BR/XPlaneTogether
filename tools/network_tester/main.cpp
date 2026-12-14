#include "networking/PeerTransport.hpp"

#include <chrono>
#include <array>
#include <cstddef>
#include <iostream>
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
}

int main(int argc, char** argv) {
  if (argc == 2 && std::string(argv[1]) == "self-test") return selfTest();
  if (argc != 2 || (std::string(argv[1]) != "host" && std::string(argv[1]) != "join")) {
    std::cerr << "Usage: XPlaneTogether-NetworkTester host|join|self-test\n"; return 2;
  }
  xpt::network::PeerTransport peer; std::string error;
  if (std::string(argv[1]) == "host") {
    auto invitation = peer.createInvitation(20s, &error); if (!invitation) { std::cerr << error << '\n'; return 1; }
    std::cout << "INVITATION\n" << *invitation << "\n\nPaste response: " << std::flush;
    std::string response; std::getline(std::cin, response); if (!peer.acceptResponse(response, &error)) { std::cerr << error << '\n'; return 1; }
  } else {
    std::cout << "Paste invitation: " << std::flush; std::string invitation; std::getline(std::cin, invitation);
    auto response = peer.acceptInvitation(invitation, 20s, &error); if (!response) { std::cerr << error << '\n'; return 1; }
    std::cout << "RESPONSE\n" << *response << "\n";
  }
  if (!peer.waitConnected(30s)) { std::cerr << "Direct ICE connection failed. Check CGNAT/firewall/IPv6 availability. No TURN relay was attempted.\n"; return 1; }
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
