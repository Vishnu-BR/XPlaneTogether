#pragma once

#include "protocol/CockpitWire.hpp"
#include "session/FlightTransitionGeometry.hpp"

#include <chrono>

namespace xpt::session {
enum class CockpitPhase {
  Independent, JoinRequestSent, JoinRequested, InviteSent, InviteReceived, GuestLoading,
  HostPreparing, GuestPreparing, GuestReady, Host, Guest
};

// Simulator-independent peer agreement. X-Plane reports guest readiness after applying the first snapshot.
class CockpitLink {
 public:
  using Time = std::chrono::steady_clock::time_point;
  using Signal = protocol::CockpitSignal;
  using Verb = protocol::CockpitVerb;

  std::optional<Signal> invite(std::uint32_t id, std::string airframe, Time now, EntryMode mode = EntryMode::Parked);
  std::optional<Signal> requestJoin(std::uint32_t id, Time now);
  std::optional<Signal> answer(bool accept, Time now);
  std::optional<Signal> loadAircraft(Time now);
  std::optional<Signal> guestReady(Time now);
  std::optional<Signal> receive(const Signal& message, Time now);
  std::optional<Signal> leave();
  std::optional<Signal> tick(Time now);
  std::optional<Signal> transferAction(Time now);
  std::optional<Signal> declineTransfer(Time now);
  std::optional<Signal> reclaim();
  void remoteControlsReceived(Time now) { lastControls_ = now; }
  void reset();

  [[nodiscard]] CockpitPhase phase() const { return phase_; }
  [[nodiscard]] std::uint32_t id() const { return id_; }
  [[nodiscard]] std::uint32_t epoch() const { return epoch_; }
  [[nodiscard]] bool guestFlying() const { return guestFlying_; }
  [[nodiscard]] bool transferPending() const { return offered_; }
  [[nodiscard]] bool controlsRequested() const { return requested_; }
  [[nodiscard]] const std::string& airframe() const { return airframe_; }
  [[nodiscard]] EntryMode entryMode() const { return entryMode_; }
  [[nodiscard]] bool active() const { return phase_ == CockpitPhase::Host || phase_ == CockpitPhase::Guest; }
  [[nodiscard]] bool receivingPose() const;
  [[nodiscard]] bool publishingPose() const;
  [[nodiscard]] bool acceptsRemoteControls(std::uint32_t id, std::uint32_t epoch) const;

 private:
  Signal signal(Verb verb) const;
  void setPhase(CockpitPhase phase, Time now);
  Signal changeOwner(bool guest, Time now);

  CockpitPhase phase_{CockpitPhase::Independent};
  std::uint32_t id_{};
  std::uint32_t epoch_{};
  std::string airframe_;
  EntryMode entryMode_{EntryMode::Parked};
  Time phaseDeadline_{};
  Time lastPeer_{};
  Time nextHeartbeat_{};
  Time transferDeadline_{};
  Time lastControls_{};
  bool guestFlying_{};
  bool offered_{};
  bool requested_{};
  bool accepted_{};
  bool loadingExtensionUsed_{};
};
}
