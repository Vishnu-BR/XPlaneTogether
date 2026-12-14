#pragma once

#include "protocol/Sf50Wire.hpp"

#include <XPLMDisplay.h>

namespace xpt::ui {
class Sf50RouteWindow {
 public:
  Sf50RouteWindow();
  ~Sf50RouteWindow();
  Sf50RouteWindow(const Sf50RouteWindow&) = delete;
  Sf50RouteWindow& operator=(const Sf50RouteWindow&) = delete;

  void update(const std::optional<protocol::Sf50Systems>& systems, const std::optional<protocol::Sf50Route>& route);
  void toggle();

 private:
  static void draw(XPLMWindowID, void*);
  static int mouse(XPLMWindowID, int, int, XPLMMouseStatus, void*);

  XPLMWindowID window_{};
  std::optional<protocol::Sf50Systems> systems_;
  std::optional<protocol::Sf50Route> route_;
  std::size_t page_{};
};
}
