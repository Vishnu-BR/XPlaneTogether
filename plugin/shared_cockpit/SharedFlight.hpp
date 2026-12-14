#pragma once

#include "networking/SeparateSession.hpp"
#include "session/B738LeverSync.hpp"
#include "session/CockpitLink.hpp"
#include "shared_cockpit/SimulatorCockpit.hpp"

namespace xpt::shared_cockpit {
enum class CockpitAction { Invite, Accept, Leave, Transfer, Reclaim, DeclineTransfer, RequestJoin, LeaveFormation, LeaveAirport };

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
  [[nodiscard]] std::uint32_t activeCockpit() const { return link_.active() ? link_.id() : 0; }
  [[nodiscard]] bool hostsCockpit() const { return link_.phase() == session::CockpitPhase::Host; }
  [[nodiscard]] bool nativePlanSupported() const { return simulator_.navigation().supported(); }
  [[nodiscard]] std::array<bool, 9> available() const;
  [[nodiscard]] const char* transferLabel() const;
  [[nodiscard]] const char* acceptLabel() const;
  [[nodiscard]] const char* formationLabel() const;
  [[nodiscard]] std::string status() const;
  [[nodiscard]] const std::string& notice() const { return notice_; }
  [[nodiscard]] const protocol::B738FmcView& b738Fmc() const { return b738Fmc_; }
  void b738CduKey(std::size_t unit, std::size_t key);
  [[nodiscard]] const std::optional<protocol::Sf50Systems>& sf50Systems() const { return sf50Systems_; }
  [[nodiscard]] const std::optional<protocol::CockpitRoute>& sharedRoute() const { return sharedRoute_; }
  [[nodiscard]] const std::optional<protocol::CockpitRoute>& secondaryRoute() const { return secondaryRoute_; }
  [[nodiscard]] bool routeAvailable() const { return sharedPanel_.has_value() || sf50Systems_.has_value(); }
  [[nodiscard]] std::vector<std::string> panelReadback() const;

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
  static int b738CommandHandler(XPLMCommandRef, XPLMCommandPhase, void*);
  static int sf50CommandHandler(XPLMCommandRef, XPLMCommandPhase, void*);
  static int panelCommandHandler(XPLMCommandRef, XPLMCommandPhase, void*);
  bool readyToJoin() const;
  [[nodiscard]] std::optional<session::EntryMode> availableEntry() const;
  void invite(session::CockpitLink::Time now);
  void leaveFormation(session::CockpitLink::Time now);
  void leaveAirport();
  void acceptInvite(session::CockpitLink::Time now);
  void updateMatch(session::CockpitLink::Time now);
  void refreshAircraftBindings(session::CockpitLink::Time now);
  void releaseAircraftBindings();
  void refreshInputEpoch();
  void queueLeverInput(const protocol::B738LeverInput& input);
  bool sendB738Input(const protocol::B738SystemsInput& input);
  void observeB738Fuel(session::CockpitLink::Time now);
  void receiveB738Overhead(const protocol::B738OverheadSnapshot& overhead, session::CockpitLink::Time now);
  bool sendSf50Input(protocol::Sf50Input input);
  void observeSf50Gear(session::CockpitLink::Time now);
  void receiveSf50Systems(protocol::Sf50Systems systems, session::CockpitLink::Time now);
  bool sendPanelInput(protocol::PanelInput input);
  void handle(network::TimedCockpitPacket packet, session::CockpitLink::Time now);
  bool send(std::optional<protocol::CockpitSignal> signal);
  void recover(bool restorePose = true, const protocol::AircraftState* departure = nullptr);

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
  std::optional<std::string> airportDeparture_;
  bool formationRequested_{};
  session::B738LeverSync b738LeverSync_;
  std::optional<protocol::B738LeverInput> pendingB738LeverInput_;
  std::uint32_t inputEpoch_{};
  std::uint32_t processedB738LeverRequest_{};
  struct FuelRequest {
    std::uint8_t value{};
    session::CockpitLink::Time expires{};
    bool sent{};
  };
  std::optional<B738Avionics::FuelPumps> b738LastFuel_;
  std::array<std::optional<FuelRequest>, 3> b738FuelRequests_;
  bool b738MouseWasDown_{};
  protocol::B738FmcView b738Fmc_;
  struct GearRequest {
    bool down{};
    session::CockpitLink::Time expires{};
  };
  std::optional<GearRequest> sf50GuestGear_;
  std::optional<bool> sf50LastGear_;
  bool sf50MouseWasDown_{};
  std::optional<protocol::Sf50Systems> sf50Systems_;
  std::optional<protocol::CockpitRoute> sharedRoute_;
  std::optional<protocol::CockpitRoute> secondaryRoute_;
  std::optional<protocol::PanelState> sharedPanel_;
  sync::AircraftInterpolator pose_{std::chrono::milliseconds(65)};
  session::CockpitLink::Time lastSnapshot_{}, nextSnapshot_{}, nextSystems_{}, nextControls_{}, firstInput_{}, nextCommand_{};
  session::CockpitLink::Time nextAircraftBindingAttempt_{}, nextCdu_{}, nextSharedRoute_{}, nextNativePlan_{};
  bool peerSupportsNativePlans_{};
  std::string notice_;
};
}
