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
  [[nodiscard]] bool hidePeer() const;
  [[nodiscard]] bool mirrorsPeer() const;
  [[nodiscard]] std::array<bool, 6> available() const;
  [[nodiscard]] const char* transferLabel() const;
  [[nodiscard]] std::string status() const;
  [[nodiscard]] const std::string& notice() const { return notice_; }

 private:
  static int commandHandler(XPLMCommandRef, XPLMCommandPhase, void*);
  bool readyToJoin() const;
  void handle(network::TimedCockpitPacket packet, session::CockpitLink::Time now);
  void send(std::optional<protocol::CockpitSignal> signal);
  void recover();

  network::SeparateSession& transport_;
  SimulatorCockpit simulator_;
  session::CockpitLink link_;
  std::uint32_t generation_{};
  std::uint32_t nextId_{};
  bool connected_{};
  std::optional<protocol::AircraftState> local_, remote_;
  std::optional<protocol::CockpitSnapshot> snapshot_;
  std::optional<protocol::FlightControls> controls_;
  sync::AircraftInterpolator pose_{std::chrono::milliseconds(65)};
  session::CockpitLink::Time lastSnapshot_{}, nextSnapshot_{}, nextSystems_{}, nextControls_{}, firstInput_{}, nextCommand_{};
  std::string notice_;
};
}
