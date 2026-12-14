#pragma once

#include "protocol/Sf50Wire.hpp"

#include <XPLMDataAccess.h>
#include <XPLMUtilities.h>

namespace xpt::shared_cockpit {
class Sf50Cockpit {
 public:
  using Binding = std::pair<XPLMCommandRef, protocol::Sf50Input>;

  Sf50Cockpit();
  [[nodiscard]] bool ready() const;
  [[nodiscard]] const std::vector<Binding>& bindings() const { return bindings_; }
  [[nodiscard]] bool applying() const { return applying_; }
  [[nodiscard]] bool mouseInCockpit() const;
  [[nodiscard]] std::optional<bool> gearLeverDown() const;
  [[nodiscard]] protocol::Sf50Systems systems() const;
  [[nodiscard]] protocol::Sf50Route route() const;
  bool apply(protocol::Sf50Input input, bool onGround) const;
  void mirror(const protocol::Sf50Systems& systems, bool skipGear = false);

 private:
  std::array<XPLMCommandRef, static_cast<std::size_t>(protocol::Sf50Panel::Count)> panel_{};
  std::array<std::array<XPLMCommandRef, protocol::kSf50GpsKeys.size()>, 2> gps_{};
  std::array<XPLMDataRef, protocol::kSf50SwitchCount> switches_{};
  std::array<XPLMDataRef, protocol::kSf50ApLabels.size()> modes_{};
  XPLMDataRef gearAnimation_{}, externalView_{};
  std::vector<Binding> bindings_;
  bool applying_{};
};
}
