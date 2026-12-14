#pragma once

#include <XPLMDisplay.h>

#include <string>
#include <vector>

namespace xpt::ui {
class NativeWindow {
 public:
  NativeWindow();
  ~NativeWindow();
  NativeWindow(const NativeWindow&) = delete;
  NativeWindow& operator=(const NativeWindow&) = delete;
  void show();
  void hide();
  [[nodiscard]] bool visible() const;
  void setLines(std::vector<std::string> lines);
  [[nodiscard]] bool valid() const noexcept { return window_ != nullptr; }

 private:
  XPLMWindowID window_{nullptr};
  std::vector<std::string> lines_;
  static void draw(XPLMWindowID window, void* refcon);
  static int mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon);
};
}
