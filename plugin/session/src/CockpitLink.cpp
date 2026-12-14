#include "session/CockpitLink.hpp"

namespace xpt::session {
namespace {
using namespace std::chrono_literals;
using Phase = CockpitPhase;

bool newer(std::uint32_t sequence, std::uint32_t previous) {
  const auto difference = sequence - previous;
  return difference != 0 && difference < 0x80000000u;
}
}

CockpitLink::Signal CockpitLink::signal(Verb verb) const {
  return {verb, id_, epoch_, verb == Verb::Invite || verb == Verb::InviteAirborne ? airframe_ : std::string{}};
}

void CockpitLink::setPhase(Phase phase, Time now) {
  phase_ = phase;
  if (phase == Phase::GuestLoading) phaseDeadline_ = now + 90s;
  else if (phase == Phase::InviteReceived || phase == Phase::InviteSent ||
           phase == Phase::JoinRequested || phase == Phase::JoinRequestSent) phaseDeadline_ = now + 30s;
  else phaseDeadline_ = now + 6s;
  lastPeer_ = now;
  nextHeartbeat_ = now;
}

std::optional<CockpitLink::Signal> CockpitLink::invite(std::uint32_t id, std::string airframe, Time now, EntryMode mode) {
  if (id == 0 || airframe.empty() || (phase_ != Phase::Independent &&
      (phase_ != Phase::JoinRequested || id != id_ || now >= phaseDeadline_))) return std::nullopt;
  id_ = id;
  epoch_ = 1;
  airframe_ = std::move(airframe);
  entryMode_ = mode;
  setPhase(Phase::InviteSent, now);
  return signal(mode == EntryMode::Airborne ? Verb::InviteAirborne : Verb::Invite);
}

std::optional<CockpitLink::Signal> CockpitLink::requestJoin(std::uint32_t id, Time now) {
  if (phase_ != Phase::Independent || id == 0) return std::nullopt;
  id_ = id;
  epoch_ = 1;
  setPhase(Phase::JoinRequestSent, now);
  return signal(Verb::RequestJoin);
}

std::optional<CockpitLink::Signal> CockpitLink::answer(bool accept, Time now) {
  if (phase_ != Phase::InviteReceived && phase_ != Phase::GuestLoading) return std::nullopt;
  if (!accept || now >= phaseDeadline_) return leave();
  setPhase(Phase::GuestPreparing, now);
  return signal(Verb::Accept);
}

std::optional<CockpitLink::Signal> CockpitLink::loadAircraft(Time now) {
  if (phase_ != Phase::InviteReceived || entryMode_ != EntryMode::Parked || now >= phaseDeadline_)
    return std::nullopt;
  setPhase(Phase::GuestLoading, now);
  return signal(Verb::LoadingAircraft);
}

std::optional<CockpitLink::Signal> CockpitLink::guestReady(Time now) {
  if (phase_ != Phase::GuestPreparing) return std::nullopt;
  setPhase(Phase::GuestReady, now);
  return signal(Verb::Ready);
}

std::optional<CockpitLink::Signal> CockpitLink::receive(const Signal& message, Time now) {
  if (message.verb == Verb::RequestJoin) {
    if (phase_ == Phase::Independent && message.cockpit != 0 && message.epoch == 1) {
      id_ = message.cockpit;
      epoch_ = message.epoch;
      setPhase(Phase::JoinRequested, now);
    } else if (message.cockpit != id_) {
      return Signal{Verb::Leave, message.cockpit, message.epoch, {}};
    }
    return std::nullopt;
  }
  if (message.verb == Verb::Invite || message.verb == Verb::InviteAirborne) {
    const bool response = phase_ == Phase::JoinRequestSent && message.cockpit == id_ && now < phaseDeadline_;
    if ((phase_ == Phase::Independent || response) && message.cockpit != 0 && message.epoch == 1) {
      id_ = message.cockpit;
      epoch_ = message.epoch;
      airframe_ = message.airframe;
      entryMode_ = message.verb == Verb::InviteAirborne ? EntryMode::Airborne : EntryMode::Parked;
      setPhase(Phase::InviteReceived, now);
    } else if (phase_ == Phase::InviteSent) {
      return Signal{Verb::Leave, message.cockpit, message.epoch, {}};
    }
    return std::nullopt;
  }
  if (phase_ == Phase::Independent || message.cockpit != id_) return std::nullopt;
  if (message.verb == Verb::Leave) {
    reset();
    return std::nullopt;
  }
  if (phase_ == Phase::Guest && (message.verb == Verb::OwnerHost || message.verb == Verb::OwnerGuest)) {
    if (message.verb == Verb::OwnerGuest && (!accepted_ || now >= transferDeadline_)) return std::nullopt;
    if (newer(message.epoch, epoch_)) {
      epoch_ = message.epoch;
      guestFlying_ = message.verb == Verb::OwnerGuest;
      offered_ = false;
      requested_ = false;
      accepted_ = false;
      lastPeer_ = now;
    }
    return std::nullopt;
  }
  if (message.epoch != epoch_) return std::nullopt;
  if (phase_ == Phase::InviteSent && entryMode_ == EntryMode::Parked && message.verb == Verb::LoadingAircraft &&
      now < phaseDeadline_ && !loadingExtensionUsed_) {
    phaseDeadline_ = now + 90s;
    loadingExtensionUsed_ = true;
  } else if (phase_ == Phase::InviteSent && message.verb == Verb::Accept && now < phaseDeadline_) {
    setPhase(Phase::HostPreparing, now);
  } else if (phase_ == Phase::HostPreparing && message.verb == Verb::Ready) {
    setPhase(Phase::Host, now);
    return signal(Verb::Commit);
  } else if (phase_ == Phase::GuestReady && message.verb == Verb::Commit) {
    setPhase(Phase::Guest, now);
  } else if (active() && message.verb == Verb::KeepAlive) {
    lastPeer_ = now;
  } else if (phase_ == Phase::Host && !guestFlying_ && message.verb == Verb::RequestControls) {
    requested_ = true;
    transferDeadline_ = now + 15s;
  } else if (phase_ == Phase::Guest && !guestFlying_ && message.verb == Verb::OfferControls) {
    offered_ = true;
    transferDeadline_ = now + 10s;
  } else if (phase_ == Phase::Host && offered_ && now < transferDeadline_ &&
             message.verb == Verb::AcceptControls) {
    return changeOwner(true, now);
  } else if (phase_ == Phase::Host && !guestFlying_ && message.verb == Verb::DeclineControls) {
    offered_ = false;
    requested_ = false;
  } else if (phase_ == Phase::Host && guestFlying_ && message.verb == Verb::ReturnControls) {
    return changeOwner(false, now);
  }
  return std::nullopt;
}

std::optional<CockpitLink::Signal> CockpitLink::leave() {
  if (phase_ == Phase::Independent) return std::nullopt;
  const auto message = signal(Verb::Leave);
  reset();
  return message;
}

std::optional<CockpitLink::Signal> CockpitLink::tick(Time now) {
  if (phase_ == Phase::Independent) return std::nullopt;
  if (!active()) return now >= phaseDeadline_ ? leave() : std::nullopt;
  if (now - lastPeer_ > 3s) return leave();
  if (now >= transferDeadline_) {
    offered_ = false;
    requested_ = false;
    accepted_ = false;
  }
  if (phase_ == Phase::Host && guestFlying_ && now - lastControls_ > 800ms)
    return changeOwner(false, now);
  if (now >= nextHeartbeat_) {
    nextHeartbeat_ = now + 500ms;
    return signal(Verb::KeepAlive);
  }
  return std::nullopt;
}

std::optional<CockpitLink::Signal> CockpitLink::transferAction(Time now) {
  if (phase_ == Phase::Host && !guestFlying_ && !offered_) {
    offered_ = true;
    transferDeadline_ = now + 10s;
    return signal(Verb::OfferControls);
  }
  if (phase_ != Phase::Guest) return std::nullopt;
  if (guestFlying_) return signal(Verb::ReturnControls);
  if (offered_ && now < transferDeadline_) {
    offered_ = false;
    requested_ = true;
    accepted_ = true;
    return signal(Verb::AcceptControls);
  }
  if (!requested_) {
    requested_ = true;
    transferDeadline_ = now + 15s;
    return signal(Verb::RequestControls);
  }
  return std::nullopt;
}

std::optional<CockpitLink::Signal> CockpitLink::declineTransfer(Time now) {
  if (phase_ != Phase::Guest || !offered_ || now >= transferDeadline_) return std::nullopt;
  offered_ = false;
  requested_ = false;
  return signal(Verb::DeclineControls);
}

std::optional<CockpitLink::Signal> CockpitLink::reclaim() {
  if (phase_ != Phase::Host || (!guestFlying_ && !offered_ && !requested_)) return std::nullopt;
  return changeOwner(false, Time{});
}

CockpitLink::Signal CockpitLink::changeOwner(bool guest, Time now) {
  guestFlying_ = guest;
  if (++epoch_ == 0) ++epoch_;
  lastControls_ = now;
  offered_ = false;
  requested_ = false;
  return signal(guest ? Verb::OwnerGuest : Verb::OwnerHost);
}

bool CockpitLink::receivingPose() const {
  return phase_ == Phase::GuestPreparing || phase_ == Phase::GuestReady || phase_ == Phase::Guest;
}

bool CockpitLink::publishingPose() const { return phase_ == Phase::HostPreparing || phase_ == Phase::Host; }

bool CockpitLink::acceptsRemoteControls(std::uint32_t id, std::uint32_t epoch) const {
  return phase_ == Phase::Host && guestFlying_ && id == id_ && epoch == epoch_;
}

void CockpitLink::reset() { *this = {}; }
}
