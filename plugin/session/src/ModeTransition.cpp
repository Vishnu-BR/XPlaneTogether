#include "session/ModeTransition.hpp"

namespace xpt::session {
namespace {
using namespace std::chrono_literals;
std::chrono::seconds timeoutFor(TransitionState state) {
  switch (state) {
    case TransitionState::AwaitAcceptance: return 30s;
    case TransitionState::LoadAircraft: return 60s;
    case TransitionState::Synchronize: return 15s;
    case TransitionState::Verify: return 10s;
    default: return 5s;
  }
}
}
ModeTransition::ModeTransition(FlightMode initial) : mode_(initial), target_(initial) {}
bool ModeTransition::handle(TransitionEvent event, std::chrono::steady_clock::time_point now, std::string reason) {
  if (event == TransitionEvent::Failure || event == TransitionEvent::Cancel) {
    if (state_ == TransitionState::Idle) return false;
    fail(now, reason.empty() ? (event == TransitionEvent::Cancel ? "transition cancelled" : "transition failed") : std::move(reason)); return true;
  }
  switch (state_) {
    case TransitionState::Idle:
      if (event != TransitionEvent::Begin) return false;
      target_ = mode_ == FlightMode::SeparateAircraft ? FlightMode::SharedCockpit : FlightMode::SeparateAircraft;
      lastError_.clear(); advance(TransitionState::Prepare, now); return true;
    case TransitionState::Prepare: if (event == TransitionEvent::Prepared) { advance(TransitionState::AwaitAcceptance, now); return true; } return false;
    case TransitionState::AwaitAcceptance: if (event == TransitionEvent::Accepted) { advance(TransitionState::LoadAircraft, now); return true; } return false;
    case TransitionState::LoadAircraft: if (event == TransitionEvent::AircraftLoaded) { advance(TransitionState::Synchronize, now); return true; } return false;
    case TransitionState::Synchronize: if (event == TransitionEvent::SnapshotApplied) { advance(TransitionState::Verify, now); return true; } return false;
    case TransitionState::Verify: if (event == TransitionEvent::Verified) { advance(TransitionState::Commit, now); return true; } return false;
    case TransitionState::Commit: if (event == TransitionEvent::Committed) { mode_ = target_; state_ = TransitionState::Idle; return true; } return false;
    case TransitionState::Abort: if (event == TransitionEvent::RecoveryComplete) { advance(TransitionState::Recover, now); return true; } return false;
    case TransitionState::Recover: if (event == TransitionEvent::RecoveryComplete) { target_ = mode_; state_ = TransitionState::Idle; return true; } return false;
  }
  return false;
}
bool ModeTransition::checkTimeout(std::chrono::steady_clock::time_point now) {
  if (state_ == TransitionState::Idle || state_ == TransitionState::Abort || state_ == TransitionState::Recover || now < deadline_) return false;
  fail(now, "transition timed out"); return true;
}
void ModeTransition::advance(TransitionState state, std::chrono::steady_clock::time_point now) { state_ = state; deadline_ = now + timeoutFor(state); }
void ModeTransition::fail(std::chrono::steady_clock::time_point now, std::string reason) { lastError_ = std::move(reason); advance(TransitionState::Abort, now); }
}
