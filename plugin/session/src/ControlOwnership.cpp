#include "session/ControlOwnership.hpp"

namespace xpt::session {
ControlOwnership::ControlOwnership(Participant host) : host_(host) { state_.pilotFlying = host; }
bool ControlOwnership::requestControls(Participant requester) {
  if (state_.transfer != TransferStatus::Idle || requester == state_.pilotFlying) return false;
  state_.transfer = TransferStatus::Requested; state_.proposedOwner = requester; return true;
}
bool ControlOwnership::offerControls(Participant currentOwner, Participant recipient) {
  if (state_.transfer != TransferStatus::Idle || currentOwner != state_.pilotFlying || recipient == currentOwner) return false;
  state_.transfer = TransferStatus::Offered; state_.proposedOwner = recipient; return true;
}
bool ControlOwnership::accept(Participant actor) {
  if (!state_.proposedOwner || actor != *state_.proposedOwner) return false;
  transferTo(actor); return true;
}
bool ControlOwnership::decline(Participant actor) {
  if (!state_.proposedOwner || actor != *state_.proposedOwner) return false;
  clearPending(); return true;
}
void ControlOwnership::emergencyReclaim(Participant host) { if (host == host_) transferTo(host_); }
void ControlOwnership::peerDisconnected(Participant disconnected, Participant host) {
  if (host == host_ && (state_.pilotFlying == disconnected || state_.proposedOwner == disconnected)) transferTo(host_);
}
bool ControlOwnership::mayApplyControls(Participant actor, std::uint32_t epoch) const noexcept {
  return actor == state_.pilotFlying && epoch == state_.epoch && state_.transfer == TransferStatus::Idle;
}
void ControlOwnership::clearPending() noexcept { state_.transfer = TransferStatus::Idle; state_.proposedOwner.reset(); }
void ControlOwnership::transferTo(Participant owner) noexcept {
  state_.pilotFlying = owner; ++state_.epoch; if (state_.epoch == 0) state_.epoch = 1; clearPending();
}
}
