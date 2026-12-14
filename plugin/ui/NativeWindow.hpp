#pragma once

#include <XPLMDisplay.h>

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace xpt::ui {
enum class Action { Create, Copy, Join, Apply, Disconnect, Count };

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
  void update(std::vector<std::string> lines, std::array<bool, 5> enabled, std::string copyLabel);

 private:
  XPLMWindowID window_{nullptr};
  std::function<void(Action)> onAction_;
  std::vector<std::string> lines_;
  std::array<bool, 5> enabled_{};
  std::string copyLabel_{"Copy invitation"};
  static void draw(XPLMWindowID window, void* refcon);
  static int mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon);
};
}
