#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace xpt::network {

enum class Channel { Position, FlightControls, CockpitCommands, Snapshots, Session };
enum class ConnectionState { New, Connecting, Connected, Disconnected, Failed, Closed };

struct IncomingMessage { Channel channel; std::vector<std::byte> bytes; };
struct NetworkStats {
  ConnectionState state{ConnectionState::New};
  std::optional<std::chrono::milliseconds> rtt;
  std::uint64_t bytesSent{0};
  std::uint64_t bytesReceived{0};
  std::string localAddress;
  std::string remoteAddress;
  std::string error;
};

class PeerTransport {
 public:
  explicit PeerTransport(std::vector<std::string> stunServers = {"stun:stun.l.google.com:19302"});
  ~PeerTransport();
  PeerTransport(const PeerTransport&) = delete;
  PeerTransport& operator=(const PeerTransport&) = delete;

  std::optional<std::string> createInvitation(std::chrono::seconds timeout, std::string* error = nullptr);
  std::optional<std::string> acceptInvitation(std::string_view invitation, std::chrono::seconds timeout, std::string* error = nullptr);
  bool acceptResponse(std::string_view response, std::string* error = nullptr);
  bool waitConnected(std::chrono::seconds timeout);
  bool send(Channel channel, std::span<const std::byte> bytes);
  std::optional<IncomingMessage> receive();
  [[nodiscard]] NetworkStats stats() const;
  void close();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
