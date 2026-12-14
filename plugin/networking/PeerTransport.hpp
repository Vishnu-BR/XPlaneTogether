#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace xpt::network {

enum class Channel { Position, FlightControls, CockpitCommands, Snapshots, Session, Navigation, Count };
enum class ConnectionState { New, Connecting, Connected, Disconnected, Failed, Closed };
enum class AddressFamily { Unknown, Ipv4, Ipv6 };

inline constexpr std::size_t kMaxSignalCode = 24 * 1024;
struct IncomingMessage {
  Channel channel;
  std::vector<std::byte> bytes;
  std::chrono::steady_clock::time_point receivedAt;
};
struct NetworkStats {
  ConnectionState state{ConnectionState::New};
  std::optional<std::chrono::milliseconds> rtt;
  std::uint64_t bytesSent{0};
  std::uint64_t bytesReceived{0};
  std::string localAddress;
  std::string remoteAddress;
  AddressFamily addressFamily{AddressFamily::Unknown};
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
  void beginInvitation();
  void beginAnswer(std::string_view invitation);
  [[nodiscard]] std::optional<std::string> localCode(bool allowIncompleteGathering = false) const;
  bool acceptResponse(std::string_view response, std::string* error = nullptr);
  bool waitConnected(std::chrono::seconds timeout);
  bool send(Channel channel, std::span<const std::byte> bytes);
  std::optional<IncomingMessage> receive();
  [[nodiscard]] bool reliableOverflow() const;
  [[nodiscard]] NetworkStats stats() const;
  void close();
  static void shutdownRuntime();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
