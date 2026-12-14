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

struct TimedCockpitPacket {
  protocol::Packet packet;
  std::chrono::steady_clock::time_point receivedAt;
  std::uint32_t generation;
};

class SeparateSession {
 public:
  explicit SeparateSession(std::vector<std::string> stunServers = {"stun:stun.l.google.com:19302"});
  ~SeparateSession();
  bool submit(SessionAction action, std::string code = {});
  void publishAircraft(protocol::AircraftState aircraft);
  [[nodiscard]] SessionView view() const;
  std::optional<sync::TimedAircraftState> receiveAircraft();
  bool sendCockpit(protocol::Packet packet, std::uint32_t generation);
  std::optional<TimedCockpitPacket> receiveCockpit();

 private:
  struct Command { SessionAction action; std::string code; };
  void run(std::stop_token stop, const std::vector<std::string>& stunServers);

  BoundedQueue<Command> commands_{8};
  BoundedQueue<protocol::AircraftState> outbound_{1};
  BoundedQueue<sync::TimedAircraftState> inbound_{32};
  BoundedQueue<TimedCockpitPacket> commandsOut_{32};
  BoundedQueue<TimedCockpitPacket> controlsOut_{1};
  BoundedQueue<TimedCockpitPacket> stateOut_{1};
  BoundedQueue<TimedCockpitPacket> commandsIn_{32};
  BoundedQueue<TimedCockpitPacket> controlsIn_{1};
  BoundedQueue<TimedCockpitPacket> stateIn_{4};
  using SnapshotQueue = BoundedQueue<TimedCockpitPacket>;
  std::array<SnapshotQueue, 8> snapshotsOut_{SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1},
                                             SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}};
  std::array<SnapshotQueue, 8> snapshotsIn_{SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1},
                                            SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}, SnapshotQueue{1}};
  mutable std::mutex viewMutex_;
  SessionView view_;
  std::jthread worker_;
};
}
