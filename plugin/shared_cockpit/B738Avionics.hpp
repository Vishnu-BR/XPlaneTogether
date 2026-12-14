#pragma once

#include "protocol/B738AvionicsWire.hpp"

#include <XPLMDataAccess.h>
#include <XPLMUtilities.h>

#include <chrono>
#include <utility>

namespace xpt::shared_cockpit {
class B738Avionics {
 public:
  using Time = std::chrono::steady_clock::time_point;
  using Binding = std::pair<XPLMCommandRef, protocol::B738SystemsInput>;
  using FuelPumps = std::array<std::uint8_t, 3>;

  B738Avionics();
  ~B738Avionics();
  B738Avionics(const B738Avionics&) = delete;
  B738Avionics& operator=(const B738Avionics&) = delete;

  [[nodiscard]] const std::vector<Binding>& bindings() const { return bindings_; }
  [[nodiscard]] bool mirroring() const { return mirroring_; }
  [[nodiscard]] protocol::B738OverheadSnapshot overhead() const;
  [[nodiscard]] FuelPumps fuelPumps() const;
  [[nodiscard]] std::optional<protocol::B738CduScreen> cdu(std::size_t unit) const;
  [[nodiscard]] XPLMCommandRef cduKey(std::size_t unit, std::size_t index) const;
  void mirror(const protocol::B738OverheadSnapshot& overhead, std::uint8_t pendingFuel = 0);
  bool applyInput(const protocol::B738SystemsInput& input, Time now);
  void tick(Time now);
  void releaseApu();

 private:
  [[nodiscard]] std::uint8_t readSwitch(std::size_t index) const;
  bool writeSwitch(std::size_t index, std::uint8_t value) const;

  std::array<XPLMDataRef, protocol::kB738SwitchCount> switches_{};
  std::array<XPLMDataRef, protocol::kB738McpLabels.size()> mcpLights_{};
  std::array<XPLMCommandRef, static_cast<std::size_t>(protocol::B738Button::Count)> buttons_{};
  std::array<std::array<XPLMDataRef, protocol::kB738CduRows>, 2> lines_{};
  std::array<XPLMDataRef, 2> execLights_{};
  std::array<std::array<XPLMCommandRef, protocol::kB738CduKeys.size()>, 2> cduKeys_{};
  std::vector<Binding> bindings_;
  XPLMCommandRef heldApu_{};
  Time apuDeadline_{};
  bool mirroring_{};
};
}
