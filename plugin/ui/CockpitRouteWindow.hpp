#pragma once

#include "protocol/CockpitPanelWire.hpp"
#include "protocol/Sf50Wire.hpp"

#include <XPLMDisplay.h>

namespace xpt::ui {
class CockpitRouteWindow {
 public:
  CockpitRouteWindow();
  ~CockpitRouteWindow();
  CockpitRouteWindow(const CockpitRouteWindow&) = delete;
  CockpitRouteWindow& operator=(const CockpitRouteWindow&) = delete;

  void update(bool available, const std::optional<protocol::Sf50Systems>& avionics,
              const std::optional<protocol::CockpitRoute>& route, const std::optional<protocol::CockpitRoute>& secondary,
              std::vector<std::string> readback);
  void toggle();

 private:
  static void draw(XPLMWindowID, void*);
  static int mouse(XPLMWindowID, int, int, XPLMMouseStatus, void*);
  [[nodiscard]] const std::optional<protocol::CockpitRoute>& visibleRoute() const;

  XPLMWindowID window_{};
  std::optional<protocol::Sf50Systems> systems_;
  std::optional<protocol::CockpitRoute> route_;
  std::optional<protocol::CockpitRoute> secondary_;
  std::vector<std::string> readback_;
  bool available_{};
  bool showSystems_{};
  bool showSecondary_{};
  std::size_t page_{};
};
}
