#pragma once

#include "config/Settings.hpp"

#include <XPLMDisplay.h>

#include <functional>

namespace xpt::ui {
class SettingsWindow {
 public:
  explicit SettingsWindow(std::function<bool(const config::Settings&)> apply);
  ~SettingsWindow();
  SettingsWindow(const SettingsWindow&) = delete;
  SettingsWindow& operator=(const SettingsWindow&) = delete;
  void toggle(const config::Settings& settings);

 private:
  enum class Edit { None, Pilot, Callsign };
  static void draw(XPLMWindowID, void*);
  static int mouse(XPLMWindowID, int, int, XPLMMouseStatus, void*);
  static void keyboard(XPLMWindowID, char, XPLMKeyFlags, char, void*, int);
  void close();
  XPLMWindowID window_{};
  std::function<bool(const config::Settings&)> apply_;
  config::Settings settings_;
  Edit edit_{Edit::None};
  std::string message_;
};
}
