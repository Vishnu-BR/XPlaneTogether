#pragma once

#include <XPLMDisplay.h>

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace xpt::ui {
enum class Action {
  Create, Copy, Join, Apply, Disconnect, Invite, Accept, Leave, Transfer, Reclaim, DeclineTransfer,
  RequestJoin, LeaveFormation, LeaveAirport, B738Fmc, SharedRoute, Diagnostics, Settings, Reconnect, Count
};
using ActionsEnabled = std::array<bool, static_cast<std::size_t>(Action::Count)>;

class NativeWindow {
 public:
  explicit NativeWindow(std::function<void(Action)> onAction);
  ~NativeWindow();
  NativeWindow(const NativeWindow&) = delete;
  NativeWindow& operator=(const NativeWindow&) = delete;
  void show();
  void hide();
  [[nodiscard]] bool visible() const;
  [[nodiscard]] bool valid() const noexcept { return window_ != nullptr; }
  void update(std::vector<std::string> lines, ActionsEnabled enabled, std::string copyLabel,
              const char* transferLabel = "Request controls", const char* acceptLabel = "Accept cockpit invite",
              const char* formationLabel = "Spawn near peer");

 private:
  XPLMWindowID window_{nullptr};
  std::function<void(Action)> onAction_;
  std::vector<std::string> lines_;
  ActionsEnabled enabled_{};
  std::string copyLabel_{"Copy invitation"};
  const char* transferLabel_{"Request controls"};
  const char* acceptLabel_{"Accept cockpit invite"};
  const char* formationLabel_{"Spawn near peer"};
  static void draw(XPLMWindowID window, void* refcon);
  static int mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon);
};
}
