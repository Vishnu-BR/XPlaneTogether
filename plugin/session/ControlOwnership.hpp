#pragma once

#include <cstdint>
#include <optional>

namespace xpt::session {

enum class Participant : std::uint8_t { Host = 0, Guest = 1 };
enum class TransferStatus : std::uint8_t { Idle, Requested, Offered };

struct OwnershipSnapshot {
  Participant pilotFlying{Participant::Host};
  std::uint32_t epoch{1};
  TransferStatus transfer{TransferStatus::Idle};
  std::optional<Participant> proposedOwner;
};

class ControlOwnership {
 public:
  explicit ControlOwnership(Participant host = Participant::Host);
  bool requestControls(Participant requester);
  bool offerControls(Participant currentOwner, Participant recipient);
  bool accept(Participant actor);
  bool decline(Participant actor);
  void emergencyReclaim(Participant host);
  void peerDisconnected(Participant disconnected, Participant host);
  [[nodiscard]] bool mayApplyControls(Participant actor, std::uint32_t epoch) const noexcept;
  [[nodiscard]] const OwnershipSnapshot& snapshot() const noexcept { return state_; }

 private:
  OwnershipSnapshot state_;
  Participant host_;
  void clearPending() noexcept;
  void transferTo(Participant owner) noexcept;
};
}
