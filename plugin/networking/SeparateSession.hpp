#pragma once

#include "core/BoundedQueue.hpp"
#include "networking/PeerTransport.hpp"
#include "synchronization/Interpolator.hpp"

#include <mutex>
#include <thread>

namespace xpt::network {

enum class SessionPhase { Idle, GatheringInvite, GatheringResponse, AwaitingResponse, Connecting, Connected, Failed };
enum class SessionAction { Create, Join, ApplyResponse, Disconnect };

struct SessionView {
  SessionPhase phase{SessionPhase::Idle};
  std::string code;
  std::string error;
  NetworkStats stats;
  std::uint32_t generation{0};
};

class SeparateSession {
 public:
  explicit SeparateSession(std::vector<std::string> stunServers = {"stun:stun.l.google.com:19302"});
  ~SeparateSession();
  bool submit(SessionAction action, std::string code = {});
  void publishAircraft(protocol::AircraftState aircraft);
  [[nodiscard]] SessionView view() const;
  std::optional<sync::TimedAircraftState> receiveAircraft();

 private:
  struct Command { SessionAction action; std::string code; };
  void run(std::stop_token stop, const std::vector<std::string>& stunServers);

  BoundedQueue<Command> commands_{8};
  BoundedQueue<protocol::AircraftState> outbound_{1};
  BoundedQueue<sync::TimedAircraftState> inbound_{32};
  mutable std::mutex viewMutex_;
  SessionView view_;
  std::jthread worker_;
};
}
