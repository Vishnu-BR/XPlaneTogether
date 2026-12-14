#pragma once

#include "protocol/CockpitWire.hpp"
#include "shared_cockpit/B738Cockpit.hpp"
#include "shared_cockpit/ExpandedPanel.hpp"
#include "shared_cockpit/NavigationMirror.hpp"
#include "shared_cockpit/Sf50Cockpit.hpp"
#include "shared_cockpit/XPlaneDatarefs.hpp"

#include <XPLMUtilities.h>

namespace xpt::shared_cockpit {
struct CommandBinding {
  protocol::CockpitCommand id;
  XPLMCommandRef ref;
  std::optional<protocol::CockpitCommand> navId{};
  int radioIndex{};
};

class SimulatorCockpit {
 public:
  struct SavedFlight {
    protocol::CockpitSnapshot snapshot;
    protocol::CockpitSystems systems;
    std::optional<protocol::B738PanelSnapshot> b738Panel;
    std::optional<protocol::B738LeverPositions> b738Levers;
    std::optional<protocol::B738OverheadSnapshot> b738Overhead;
    std::optional<protocol::Sf50Systems> sf50Systems;
    std::optional<protocol::PanelState> panel;
  };

  SimulatorCockpit();
  [[nodiscard]] std::string airframe() const;
  [[nodiscard]] bool canMirror() const;
  protocol::CockpitSnapshot capture(const protocol::AircraftState& pose) const;
  protocol::CockpitSystems captureSystems() const;
  std::optional<protocol::CockpitRoute> captureRoute(bool secondary = false) const;
  [[nodiscard]] const NavigationMirror& navigation() const { return navigation_; }
  void mirrorNativePlan(std::size_t unit, const protocol::NativeFlightPlan& plan);
  [[nodiscard]] SavedFlight saveFlight(const protocol::AircraftState& pose) const;
  void restoreSettings(const SavedFlight& saved);
  [[nodiscard]] std::optional<std::string> groundFlightConfig(std::string_view airframe,
                                                             const protocol::AircraftState& position) const;
  bool startGroundFlight(const std::string& config) const;
  [[nodiscard]] bool airborneClearance() const;
  [[nodiscard]] bool terrainClear(const protocol::AircraftState& pose) const;
  [[nodiscard]] std::optional<std::string> nearestAirport(const protocol::AircraftState& pose) const;
  void startAtAirport(const std::string& airport) const;
  [[nodiscard]] bool placeInFormation(const protocol::AircraftState& pose, const protocol::AircraftState& original);
  protocol::FlightControls controls() const;
  bool beginGuest(const protocol::AircraftState& pose);
  void mirror(const protocol::CockpitSnapshot& snapshot, bool guestFlying = false);
  [[nodiscard]] bool poseApplied(const protocol::AircraftState& pose) const;
  void mirrorSystems(const protocol::CockpitSystems& systems);
  void mirrorB738Panel(const protocol::B738PanelSnapshot& panel);
  void mirrorB738Levers(const protocol::B738LeverPositions& positions, std::uint8_t mask);
  void mirrorB738Overhead(const protocol::B738OverheadSnapshot& overhead, std::uint8_t pendingFuel);
  void mirrorSf50(const protocol::Sf50Systems& systems, bool skipGear);
  bool mirrorPanel(const protocol::PanelState& panel, ExpandedPanel::Time now);
  bool applyControls(const protocol::FlightControls& controls, float blend);
  void returnControls();
  void restore(bool restorePose, const protocol::AircraftState* departure = nullptr);
  [[nodiscard]] bool mirroring() const { return physics_.active(); }
  [[nodiscard]] bool remotePilot() const { return input_.active(); }
  [[nodiscard]] const std::vector<CommandBinding>& bindings() const { return commands_; }
  [[nodiscard]] const std::optional<B738Cockpit>& b738() const { return b738_; }
  [[nodiscard]] std::optional<B738Cockpit>& b738() { return b738_; }
  bool loadB738Profile();
  void unloadB738Profile();
  [[nodiscard]] const std::optional<Sf50Cockpit>& sf50() const { return sf50_; }
  bool loadSf50Profile();
  void unloadSf50Profile();
  [[nodiscard]] const std::optional<ExpandedPanel>& expanded() const { return expanded_; }
  [[nodiscard]] std::optional<ExpandedPanel>& expanded() { return expanded_; }
  bool loadExpandedProfile();
  void unloadExpandedProfile();
  [[nodiscard]] std::optional<protocol::CockpitCommand> guestCommand(XPLMCommandRef ref) const;
  bool applyCommand(protocol::CockpitCommand id);

 private:
  void applyPose(const protocol::AircraftState& pose);
  void applyInstruments(const protocol::CockpitSnapshot& snapshot, bool guestFlying, bool restoring = false);
  void applySystems(const protocol::CockpitSystems& systems, bool restoring);

  XPLMDataRef airframe_{}, quaternion_{}, indicated_{}, trueAir_{}, vs_{}, agl_{};
  XPLMDataRef flap_{}, parking_{}, gear_{}, avionics_{}, battery_{}, thrust_{}, throttle_{}, mixture_{}, prop_{}, engines_{};
  XPLMDataRef headingBug_{}, altitudeTarget_{}, verticalSpeedTarget_{}, barometer_{}, speedbrake_{};
  XPLMDataRef generator_{}, pitotHeat_{}, fuelSelector_{}, transponderMode_{};
  XPLMDataRef gnsRadioFocus_{};
  std::array<XPLMDataRef, 3> position_{}, attitude_{}, velocity_{}, yoke_{}, trim_{};
  std::array<XPLMDataRef, 2> brakes_{};
  std::array<XPLMDataRef, 5> lights_{}, radios_{};
  std::array<XPLMDataRef, 4> standbyRadios_{};
  std::vector<CommandBinding> commands_;
  std::optional<B738Cockpit> b738_;
  std::optional<Sf50Cockpit> sf50_;
  std::optional<ExpandedPanel> expanded_;
  OverrideGuard physics_, input_;
  NavigationMirror navigation_;
  std::optional<SavedFlight> saved_;
  bool systemsMirrored_{};
  bool b738Mirrored_{};
  bool b738LeversMirrored_{};
  bool b738OverheadMirrored_{};
  bool sf50Mirrored_{};
  bool expandedMirrored_{};
  protocol::FlightControls startControls_;
};
}
