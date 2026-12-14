#pragma once

#include "protocol/NativeFlightPlanWire.hpp"

#include <optional>

namespace xpt::shared_cockpit {
class NavigationMirror {
 public:
  NavigationMirror();
  [[nodiscard]] bool supported() const { return available(0); }
  [[nodiscard]] std::optional<protocol::NativeFlightPlan> capture(std::size_t unit) const;
  void apply(std::size_t unit, const protocol::NativeFlightPlan& plan);
  void release(bool restore);

 private:
  using Save = unsigned int(*)(int, char*, unsigned int);
  using Load = void(*)(int, const char*, unsigned int);
  using Query = int(*)(int);
  using SetIndex = void(*)(int, int);
  struct Device {
    std::optional<protocol::NativeFlightPlan> saved;
    std::optional<std::string> appliedDocument;
    std::optional<int> appliedDestination;
  };

  [[nodiscard]] bool available(std::size_t unit) const;
  [[nodiscard]] int count(std::size_t unit) const;
  [[nodiscard]] int destination(std::size_t unit) const;
  void select(std::size_t unit, int index);
  void setDocument(std::size_t unit, const std::string& document);
  bool matchesDestination(std::size_t unit, const protocol::NativeFlightPlan& plan) const;

  Save save_{};
  Load load_{};
  Query countPlan_{}, getDestination_{};
  SetIndex setDestination_{}, clear_{};
  void (*entry_)(int, int, int*, char*, int*, int*, float*, float*){};
  std::array<Device, 2> devices_;
};
}
