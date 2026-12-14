#include "ui/B738FmcWindow.hpp"

#include <XPLMGraphics.h>

#include <algorithm>
#include <string>

namespace xpt::ui {
namespace {
constexpr int kWidth = 480;
constexpr int kHeight = 585;
struct Button {
  int x, y, width;
  std::string_view label;
  std::size_t key{};
};
constexpr int kButtonHeight = 22;

constexpr auto kButtons = [] {
  constexpr std::array<std::string_view, protocol::kB738CduKeys.size()> labels{
      "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
      "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
      "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
      ".", "+/-", "SP", "DEL", "/", "CLR",
      "1L", "2L", "3L", "4L", "5L", "6L", "1R", "2R", "3R", "4R", "5R", "6R",
      "INDEX", "RTE", "CLB", "CRZ", "DES", "PROG", "EXEC", "HOLD",
      "DEP/ARR", "LEGS", "DIR INTC", "FIX", "NAV RAD", "PREV", "NEXT"};
  std::array<Button, labels.size()> buttons{};
  int padIndex = 0;
  for (std::size_t i = 0; i < labels.size(); ++i) {
    const auto key = protocol::kB738CduKeys[i];
    if (key.starts_with("ls_")) {
      const int row = key[3] - '1';
      buttons[i] = {key.back() == 'l' ? 25 : kWidth - 57, 78 + 26 * row, 32, labels[i], i};
      continue;
    }
    buttons[i] = {20 + (padIndex % 8) * 55, 290 + (padIndex / 8) * 26, 53, labels[i], i};
    ++padIndex;
  }
  return buttons;
}();
constexpr std::array kSelectors{Button{20, 24, 92, "Captain CDU"}, Button{121, 24, 105, "First officer CDU"}};

bool contains(const Button& button, int x, int y) {
  return x >= button.x && x < button.x + button.width && y >= button.y && y < button.y + kButtonHeight;
}

void drawButton(const Button& button, int left, int top, float* color) {
  const int x = left + button.x;
  const int y = top - button.y;
  XPLMDrawTranslucentDarkBox(x, y, x + button.width, y - kButtonHeight);
  XPLMDrawString(color, x + 5, y - 15, button.label.data(), nullptr, xplmFont_Proportional);
}
}

B738FmcWindow::B738FmcWindow(std::function<void(std::size_t, std::size_t)> onKey) : onKey_(std::move(onKey)) {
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
  params.refcon = this;
  params.decorateAsFloatingWindow = xplm_WindowDecorationRoundRectangle;
  params.layer = xplm_WindowLayerFloatingWindows;
  params.contentType = xplm_WindowContentTypeOpenGL;
  window_ = XPLMCreateWindowEx(&params);
  if (window_) {
    XPLMSetWindowPositioningMode(window_, xplm_WindowPositionFree, -1);
    XPLMSetWindowTitle(window_, "XPlaneTogether - Shared 737 FMC and MCP");
    XPLMSetWindowResizingLimits(window_, kWidth, kHeight, kWidth, kHeight);
  }
}

B738FmcWindow::~B738FmcWindow() {
  if (window_) XPLMDestroyWindow(window_);
}

bool B738FmcWindow::visible() const { return window_ && XPLMGetWindowIsVisible(window_) != 0; }

void B738FmcWindow::update(const protocol::B738FmcView& view) {
  view_ = view;
  if (!view_.mcpLights && visible()) XPLMSetWindowIsVisible(window_, 0);
}

void B738FmcWindow::toggle() {
  if (!window_ || !view_.mcpLights) return;
  const bool show = !visible();
  if (show && !view_.screens[unit_] && view_.screens[1 - unit_]) unit_ = 1 - unit_;
  XPLMSetWindowIsVisible(window_, show);
  if (show) XPLMBringWindowToFront(window_);
}

void B738FmcWindow::draw(XPLMWindowID window, void* refcon) {
  const auto& self = *static_cast<B738FmcWindow*>(refcon);
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  XPLMDrawTranslucentDarkBox(left, top, right, bottom);
  float text[]{0.94F, 0.94F, 0.97F};
  float active[]{0.40F, 0.89F, 0.79F};
  float inactive[]{0.52F, 0.56F, 0.61F};
  float exec[]{1.0F, 0.75F, 0.29F};
  for (std::size_t unit = 0; unit < kSelectors.size(); ++unit)
    drawButton(kSelectors[unit], left, top, unit == self.unit_ ? active : text);

  const auto& screen = self.view_.screens[self.unit_];
  XPLMDrawTranslucentDarkBox(left + 65, top - 53, right - 65, top - 275);
  XPLMDrawString(text, left + 251, top - 39, "Host CDU", nullptr, xplmFont_Proportional);
  if (screen) {
    for (std::size_t row = 0; row < screen->rows.size(); ++row) {
      for (std::size_t column = 0; column < screen->rows[row].size(); ++column) {
        if (screen->rows[row][column] == ' ') continue;
        const char cell[]{screen->rows[row][column], '\0'};
        XPLMDrawString(text, left + 99 + static_cast<int>(column) * 12,
                       top - 66 - static_cast<int>(row) * 13, cell, nullptr, xplmFont_Proportional);
      }
    }
    if (screen->execute) XPLMDrawString(exec, left + 374, top - 39, "EXEC", nullptr, xplmFont_Proportional);
  } else {
    XPLMDrawString(inactive, left + 87, top - 86, "Waiting for this CDU", nullptr, xplmFont_Proportional);
  }
  for (const auto& button : kButtons)
    drawButton(button, left, top, screen ? (screen->execute && button.label == "EXEC" ? exec : text) : inactive);

  XPLMDrawString(active, left + 20, top - 519, "Host MCP lights", nullptr, xplmFont_Proportional);
  const auto lights = self.view_.mcpLights.value_or(0);
  std::array<std::string, 2> modes;
  for (std::size_t i = 0; i < protocol::kB738McpLabels.size(); ++i) {
    if (!(lights & (1u << i))) continue;
    auto& line = modes[i < 10 ? 0 : 1];
    if (!line.empty()) line += " / ";
    line += protocol::kB738McpLabels[i];
  }
  if (!lights) modes[0] = "None lit";
  int width = kWidth - 40;
  for (std::size_t row = 0; row < modes.size(); ++row)
    XPLMDrawString(text, left + 20, top - 540 - static_cast<int>(row) * 17,
                    modes[row].c_str(), &width, xplmFont_Proportional);
}

int B738FmcWindow::mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon) {
  if (status != xplm_MouseDown) return 1;
  auto& self = *static_cast<B738FmcWindow*>(refcon);
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  x -= left;
  y = top - y;
  for (std::size_t i = 0; i < kSelectors.size(); ++i) {
    if (contains(kSelectors[i], x, y)) {
      self.unit_ = i;
      return 1;
    }
  }
  if (self.view_.screens[self.unit_]) {
    for (const auto& button : kButtons) {
      if (contains(button, x, y)) {
        self.onKey_(self.unit_, button.key);
        break;
      }
    }
  }
  return 1;
}
}
