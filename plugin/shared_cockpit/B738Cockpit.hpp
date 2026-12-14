#pragma once

#include "protocol/CockpitWire.hpp"
#include "shared_cockpit/B738Avionics.hpp"

#include <XPLMDataAccess.h>
#include <XPLMUtilities.h>

#include <utility>

namespace xpt::shared_cockpit {
class B738Cockpit {
 public:
  using Binding = std::pair<protocol::CockpitCommand, XPLMCommandRef>;

  B738Cockpit();
  [[nodiscard]] bool ready() const;
  [[nodiscard]] const std::vector<Binding>& bindings() const { return commands_; }
  [[nodiscard]] std::optional<protocol::B738PanelSnapshot> capture() const;
  [[nodiscard]] std::optional<protocol::B738LeverPositions> levers() const;
  [[nodiscard]] bool mouseDragActive() const;
  [[nodiscard]] bool applying() const { return applying_; }
  [[nodiscard]] B738Avionics& avionics() { return avionics_; }
  [[nodiscard]] const B738Avionics& avionics() const { return avionics_; }
  [[nodiscard]] std::optional<protocol::CockpitCommand> commandFor(XPLMCommandRef ref) const;
  bool applyCommand(protocol::CockpitCommand id) const;
  void apply(const protocol::B738PanelSnapshot& panel, bool mirrorSpeedbrake = true);
  void applyLeverInput(const protocol::B738LeverInput& input, bool onGround) const;
  void mirrorLevers(const protocol::B738LeverPositions& positions, std::uint8_t mask);

 private:
  XPLMCommandRef commandRef(protocol::CockpitCommand id) const;
  void applyPosition(XPLMDataRef ref, int target, int minimum, int maximum,
                     protocol::CockpitCommand increase, protocol::CockpitCommand decrease) const;
  void applyFlightSurfaces(const protocol::B738LeverPositions& positions, std::uint8_t mask) const;

  XPLMDataRef selectedSpeed_{}, mach_{}, speedbrake_{}, landingLights_{};
  XPLMDataRef positionLights_{}, taxiLights_{}, transponderSelector_{};
  XPLMDataRef parkingValve_{};
  XPLMDataRef flaps_{}, gearRequest_{}, gearAnimation_{}, externalView_{};
  std::array<XPLMCommandRef, 3> gearCommands_{};
  std::vector<Binding> commands_;
  B738Avionics avionics_;
  bool applying_{};
};
}
