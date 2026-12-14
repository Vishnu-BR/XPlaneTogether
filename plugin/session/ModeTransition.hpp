#pragma once

#include <chrono>
#include <string>

namespace xpt::session {
enum class FlightMode { SeparateAircraft, SharedCockpit };
enum class TransitionState { Idle, Prepare, AwaitAcceptance, LoadAircraft, Synchronize, Verify, Commit, Abort, Recover };
enum class TransitionEvent { Begin, Prepared, Accepted, AircraftLoaded, SnapshotApplied, Verified, Committed, Failure, RecoveryComplete, Cancel };

class ModeTransition {
 public:
  explicit ModeTransition(FlightMode initial = FlightMode::SeparateAircraft);
  bool handle(TransitionEvent event, std::chrono::steady_clock::time_point now, std::string reason = {});
  bool checkTimeout(std::chrono::steady_clock::time_point now);
  [[nodiscard]] TransitionState state() const noexcept { return state_; }
  [[nodiscard]] FlightMode mode() const noexcept { return mode_; }
  [[nodiscard]] FlightMode targetMode() const noexcept { return target_; }
  [[nodiscard]] const std::string& lastError() const noexcept { return lastError_; }

 private:
  FlightMode mode_;
  FlightMode target_;
  TransitionState state_{TransitionState::Idle};
  std::chrono::steady_clock::time_point deadline_{};
  std::string lastError_;
  void advance(TransitionState state, std::chrono::steady_clock::time_point now);
  void fail(std::chrono::steady_clock::time_point now, std::string reason);
};
}
