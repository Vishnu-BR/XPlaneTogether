#pragma once

#include "protocol/B738AvionicsWire.hpp"

#include <XPLMDisplay.h>

#include <functional>

namespace xpt::ui {
class B738FmcWindow {
 public:
  explicit B738FmcWindow(std::function<void(std::size_t, std::size_t)> onKey);
  ~B738FmcWindow();
  B738FmcWindow(const B738FmcWindow&) = delete;
  B738FmcWindow& operator=(const B738FmcWindow&) = delete;

  void update(const protocol::B738FmcView& view);
  void toggle();
  [[nodiscard]] bool visible() const;

 private:
  static void draw(XPLMWindowID, void*);
  static int mouse(XPLMWindowID, int, int, XPLMMouseStatus, void*);

  XPLMWindowID window_{};
  std::function<void(std::size_t, std::size_t)> onKey_;
  protocol::B738FmcView view_;
  std::size_t unit_{};
};
}
