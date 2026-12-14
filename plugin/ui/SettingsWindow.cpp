#include "ui/SettingsWindow.hpp"

#include <XPLMGraphics.h>

#include <algorithm>

namespace xpt::ui {
namespace {
constexpr int kWidth = 445;
constexpr int kHeight = 444;
constexpr int kFirstRow = 38;
constexpr int kRowHeight = 32;
constexpr int kValueX = 193;
constexpr int kSaveY = 372;
constexpr int kControlHeight = 25;

const char* onOff(bool value) { return value ? "On" : "Off"; }
}

SettingsWindow::SettingsWindow(std::function<bool(const config::Settings&)> apply) : apply_(std::move(apply)) {
  int left{}, top{}, right{}, bottom{};
  XPLMGetScreenBoundsGlobal(&left, &top, &right, &bottom);
  XPLMCreateWindow_t params{};
  params.structSize = sizeof(params);
  params.left = left + std::max(0, (right - left - kWidth) / 2);
  params.top = std::min(top, bottom + (top - bottom + kHeight) / 2);
  params.right = params.left + kWidth;
  params.bottom = params.top - kHeight;
  params.drawWindowFunc = draw;
  params.handleMouseClickFunc = mouse;
  params.handleKeyFunc = keyboard;
  params.refcon = this;
  params.decorateAsFloatingWindow = xplm_WindowDecorationRoundRectangle;
  params.layer = xplm_WindowLayerFloatingWindows;
  params.contentType = xplm_WindowContentTypeOpenGL;
  window_ = XPLMCreateWindowEx(&params);
  if (window_) {
    XPLMSetWindowTitle(window_, "XPlaneTogether Settings");
    XPLMSetWindowPositioningMode(window_, xplm_WindowPositionFree, -1);
    XPLMSetWindowResizingLimits(window_, kWidth, kHeight, kWidth, kHeight);
  }
}

SettingsWindow::~SettingsWindow() {
  if (window_) XPLMDestroyWindow(window_);
}

void SettingsWindow::close() {
  if (XPLMHasKeyboardFocus(window_)) XPLMTakeKeyboardFocus(nullptr);
  XPLMSetWindowIsVisible(window_, 0);
  edit_ = Edit::None;
}

void SettingsWindow::toggle(const config::Settings& settings) {
  if (!window_) return;
  if (XPLMGetWindowIsVisible(window_)) {
    close();
    return;
  }
  settings_ = settings;
  message_.clear();
  XPLMSetWindowIsVisible(window_, 1);
  XPLMBringWindowToFront(window_);
}

void SettingsWindow::draw(XPLMWindowID window, void* refcon) {
  const auto& self = *static_cast<SettingsWindow*>(refcon);
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  XPLMDrawTranslucentDarkBox(left, top, right, bottom);
  float title[]{0.38F, 0.88F, 0.82F};
  float normal[]{0.95F, 0.95F, 0.97F};
  float secondary[]{0.69F, 0.73F, 0.78F};
  const auto& settings = self.settings_;
  const std::array labels{"Pilot name", "Callsign", "Remember last peer", "Traffic name tags", "Aircraft update rate",
                          "Interpolation delay", "Debug logging", "Share simulator time", "Share regional weather"};
  const std::array<std::string, labels.size()> values{
      settings.pilot.name, settings.pilot.callsign, onOff(settings.rememberPeer), onOff(settings.nameTags),
      std::to_string(settings.updateHz) + " Hz",
      settings.interpolationMs ? std::to_string(settings.interpolationMs) + " ms" : "Automatic",
      onOff(settings.debugLogging), onOff(settings.pilot.shareTime), onOff(settings.pilot.shareWeather)};
  for (std::size_t i = 0; i < labels.size(); ++i) {
    const int y = top - kFirstRow - static_cast<int>(i) * kRowHeight;
    const bool editing = (i == 0 && self.edit_ == Edit::Pilot) || (i == 1 && self.edit_ == Edit::Callsign);
    XPLMDrawString(normal, left + 20, y - 17, labels[i], nullptr, xplmFont_Proportional);
    XPLMDrawTranslucentDarkBox(left + kValueX, y, right - 20, y - kControlHeight);
    const auto value = values[i] + (editing ? "|" : "");
    XPLMDrawString(editing ? title : normal, left + kValueX + 8, y - 17, value.c_str(), nullptr, xplmFont_Proportional);
  }
  const std::string remembered = settings.rememberedPeer.empty() ? "Time and weather require opt-in from both seats."
                                                                : "Last peer  " + settings.rememberedPeer;
  XPLMDrawString(secondary, left + 20, top - 339, remembered.c_str(), nullptr, xplmFont_Proportional);
  XPLMDrawString(secondary, left + 20, top - 356, "Keyboard bindings are under X-Plane Settings > Keyboard.",
                  nullptr, xplmFont_Proportional);
  XPLMDrawTranslucentDarkBox(left + 20, top - kSaveY, left + 137, top - kSaveY - kControlHeight);
  XPLMDrawString(title, left + 29, top - kSaveY - 17, "Save settings", nullptr, xplmFont_Proportional);
  if (!self.message_.empty())
    XPLMDrawString(secondary, left + 151, top - kSaveY - 17, self.message_.c_str(), nullptr, xplmFont_Proportional);
}

int SettingsWindow::mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon) {
  if (status != xplm_MouseDown) return 1;
  auto& self = *static_cast<SettingsWindow*>(refcon);
  auto& settings = self.settings_;
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  x -= left;
  y = top - y;
  if (x >= 20 && x < 137 && y >= kSaveY && y < kSaveY + kControlHeight) {
    if (protocol::encodePilotIdentity(settings.pilot).empty()) self.message_ = "Enter a pilot name and callsign.";
    else self.message_ = self.apply_(settings) ? "Settings saved." : "Applied for this run. Save failed.";
    if (XPLMHasKeyboardFocus(window)) XPLMTakeKeyboardFocus(nullptr);
    self.edit_ = Edit::None;
    return 1;
  }
  if (x < kValueX || x >= kWidth - 20 || y < kFirstRow || (y - kFirstRow) % kRowHeight >= kControlHeight) return 1;
  self.message_.clear();
  const int row = (y - kFirstRow) / kRowHeight;
  if (row == 0 || row == 1) {
    self.edit_ = row == 0 ? Edit::Pilot : Edit::Callsign;
    XPLMTakeKeyboardFocus(window);
    return 1;
  }
  if (XPLMHasKeyboardFocus(window)) XPLMTakeKeyboardFocus(nullptr);
  self.edit_ = Edit::None;
  switch (row) {
    case 2: settings.rememberPeer = !settings.rememberPeer; break;
    case 3: settings.nameTags = !settings.nameTags; break;
    case 4: settings.updateHz = settings.updateHz == 30 ? 20 : settings.updateHz == 20 ? 15 : 30; break;
    case 5:
      settings.interpolationMs = settings.interpolationMs == 0 ? 65 : settings.interpolationMs == 65 ? 100
                                : settings.interpolationMs == 100 ? 150 : 0;
      break;
    case 6: settings.debugLogging = !settings.debugLogging; break;
    case 7: settings.pilot.shareTime = !settings.pilot.shareTime; break;
    case 8: settings.pilot.shareWeather = !settings.pilot.shareWeather; break;
    default: break;
  }
  return 1;
}

void SettingsWindow::keyboard(XPLMWindowID, char key, XPLMKeyFlags flags, char virtualKey, void* refcon, int losingFocus) {
  auto& self = *static_cast<SettingsWindow*>(refcon);
  if (losingFocus) {
    self.edit_ = Edit::None;
    return;
  }
  if (self.edit_ == Edit::None || !(flags & xplm_DownFlag)) return;
  const auto virtualCode = static_cast<unsigned char>(virtualKey);
  if (virtualCode == XPLM_VK_ESCAPE || virtualCode == XPLM_VK_RETURN) {
    XPLMTakeKeyboardFocus(nullptr);
    return;
  }
  if (virtualCode == XPLM_VK_TAB) {
    self.edit_ = self.edit_ == Edit::Pilot ? Edit::Callsign : Edit::Pilot;
    return;
  }
  const bool name = self.edit_ == Edit::Pilot;
  auto& field = name ? self.settings_.pilot.name : self.settings_.pilot.callsign;
  if (virtualCode == XPLM_VK_BACK) {
    if (!field.empty()) field.pop_back();
  } else if (field.size() < (name ? protocol::kPilotNameLength : protocol::kCallsignLength)) {
    if (name && key >= 32 && key <= 126) field += key;
    if (!name) {
      if (key >= 'a' && key <= 'z') key -= 'a' - 'A';
      if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || key == '-') field += key;
    }
  }
}
}
