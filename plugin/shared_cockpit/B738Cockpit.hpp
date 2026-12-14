#pragma once

#include "protocol/CockpitWire.hpp"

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
  [[nodiscard]] bool applying() const { return applying_; }
  [[nodiscard]] std::optional<protocol::CockpitCommand> commandFor(XPLMCommandRef ref) const;
  bool applyCommand(protocol::CockpitCommand id) const;
  void apply(const protocol::B738PanelSnapshot& panel);

 private:
  XPLMCommandRef commandRef(protocol::CockpitCommand id) const;
  void applyPosition(XPLMDataRef ref, int target, int minimum, int maximum,
                     protocol::CockpitCommand increase, protocol::CockpitCommand decrease) const;

  XPLMDataRef selectedSpeed_{}, mach_{}, speedbrake_{}, landingLights_{};
  XPLMDataRef positionLights_{}, taxiLights_{}, transponderSelector_{};
  XPLMDataRef parkingValve_{};
  std::vector<Binding> commands_;
  bool applying_{};
};
}
