#pragma once

#include "networking/SeparateSession.hpp"
#include "session/CockpitLink.hpp"
#include "shared_cockpit/SimulatorCockpit.hpp"

namespace xpt::shared_cockpit {
enum class CockpitAction { Invite, Accept, Leave, Transfer, Reclaim, DeclineTransfer };

class SharedFlight {
 public:
  explicit SharedFlight(network::SeparateSession& transport);
  ~SharedFlight();
  void update(const network::SessionView& session,
              const std::optional<protocol::AircraftState>& local,
              std::optional<protocol::AircraftState> remote,
              session::CockpitLink::Time now);
  void action(CockpitAction action);
  void reset(bool restorePose);
  void beforePhysics();
  void aircraftUnloaded();
  void aircraftLoaded();
  [[nodiscard]] bool hidePeer() const;
  [[nodiscard]] bool mirrorsPeer() const;
  [[nodiscard]] std::array<bool, 6> available() const;
  [[nodiscard]] const char* transferLabel() const;
  [[nodiscard]] const char* acceptLabel() const;
  [[nodiscard]] std::string status() const;
  [[nodiscard]] const std::string& notice() const { return notice_; }

 private:
  enum class MatchStage { Queued, Loading, Matched, ReturnQueued, Returning };
  struct AircraftMatch {
    std::string original;
    std::string target;
    std::string originalConfig;
    std::string targetConfig;
    SimulatorCockpit::SavedFlight saved;
    MatchStage stage{MatchStage::Queued};
    session::CockpitLink::Time deadline{};
    bool loadObserved{};
    bool returnAfterLoad{};
  };

  static int commandHandler(XPLMCommandRef, XPLMCommandPhase, void*);
  bool readyToJoin() const;
  void acceptInvite(session::CockpitLink::Time now);
  void updateMatch(session::CockpitLink::Time now);
  void refreshAircraftBindings(session::CockpitLink::Time now);
  void releaseAircraftBindings();
  void handle(network::TimedCockpitPacket packet, session::CockpitLink::Time now);
  void send(std::optional<protocol::CockpitSignal> signal);
  void recover(bool restorePose = true);

  network::SeparateSession& transport_;
  SimulatorCockpit simulator_;
  session::CockpitLink link_;
  std::uint32_t generation_{};
  std::uint32_t nextId_{};
  bool connected_{};
  bool refreshAircraftBindings_{true};
  std::optional<protocol::AircraftState> local_, remote_;
  std::optional<protocol::CockpitSnapshot> snapshot_;
  std::optional<protocol::FlightControls> controls_;
  std::optional<AircraftMatch> match_;
  sync::AircraftInterpolator pose_{std::chrono::milliseconds(65)};
  session::CockpitLink::Time lastSnapshot_{}, nextSnapshot_{}, nextSystems_{}, nextControls_{}, firstInput_{}, nextCommand_{};
  session::CockpitLink::Time nextAircraftBindingAttempt_{};
  std::string notice_;
};
}
