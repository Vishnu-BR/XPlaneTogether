#include "ui/NativeWindow.hpp"

#include <XPLMGraphics.h>

namespace xpt::ui {
namespace {
struct Button { int x; int y; int width; const char* label; };
constexpr std::array<Button, static_cast<std::size_t>(Action::Count)> buttons{{
    {20, 63, 160, "Create session"},
    {190, 63, 160, "Copy invitation"},
    {20, 104, 160, "Join from clipboard"},
    {190, 104, 160, "Apply clipboard response"},
    {360, 104, 130, "Disconnect"},
    {20, 170, 160, "Invite to my cockpit"},
    {190, 170, 160, "Accept cockpit invite"},
    {360, 170, 150, "Decline / Leave cockpit"},
    {20, 211, 160, "Controls"},
    {190, 211, 160, "Host emergency reclaim"},
    {360, 211, 150, "Decline controls"},
    {20, 252, 160, "Ask to join peer"},
    {190, 252, 160, "Leave into formation"},
    {360, 252, 150, "Leave at airport"},
    {360, 63, 150, "Shared 737 FMC / MCP"},
    {360, 133, 150, "Shared route and systems"},
    {20, 133, 160, "Network details"},
    {190, 133, 160, "Settings"},
    {360, 63, 150, "Reconnect"},
}};
constexpr int kButtonHeight = 29;
}

NativeWindow::NativeWindow(std::function<void(Action)> onAction) : onAction_(std::move(onAction)) {
  int left{}, top{}, right{}, bottom{};
  XPLMGetScreenBoundsGlobal(&left, &top, &right, &bottom);
  XPLMCreateWindow_t params{};
  params.structSize = sizeof(params);
  params.left = left + (right - left - 530) / 2;
  params.top = bottom + (top - bottom + 520) / 2;
  params.right = params.left + 530;
  params.bottom = params.top - 520;
  params.drawWindowFunc = &NativeWindow::draw;
  params.handleMouseClickFunc = &NativeWindow::mouse;
  params.refcon = this;
  params.decorateAsFloatingWindow = xplm_WindowDecorationRoundRectangle;
  params.layer = xplm_WindowLayerFloatingWindows;
  params.contentType = xplm_WindowContentTypeOpenGL;
  window_ = XPLMCreateWindowEx(&params);
  if (window_) {
    XPLMSetWindowPositioningMode(window_, xplm_WindowPositionFree, -1);
    XPLMSetWindowTitle(window_, "XPlaneTogether");
    XPLMSetWindowResizingLimits(window_, 530, 520, 530, 520);
  }
}

NativeWindow::~NativeWindow() { if (window_) XPLMDestroyWindow(window_); }
void NativeWindow::show() {
  if (!window_) return;
  XPLMSetWindowIsVisible(window_, 1);
  XPLMBringWindowToFront(window_);
}
void NativeWindow::hide() { if (window_) XPLMSetWindowIsVisible(window_, 0); }
bool NativeWindow::visible() const { return window_ && XPLMGetWindowIsVisible(window_) != 0; }

void NativeWindow::update(std::vector<std::string> lines, ActionsEnabled enabled, std::string copyLabel,
                          const char* transferLabel, const char* acceptLabel, const char* formationLabel) {
  lines_ = std::move(lines);
  enabled_ = enabled;
  copyLabel_ = std::move(copyLabel);
  transferLabel_ = transferLabel;
  acceptLabel_ = acceptLabel;
  formationLabel_ = formationLabel;
}

void NativeWindow::draw(XPLMWindowID window, void* refcon) {
  const auto& self = *static_cast<NativeWindow*>(refcon);
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  XPLMDrawTranslucentDarkBox(left, top, right, bottom);
  float heading[]{0.35F, 0.85F, 1.0F};
  float body[]{0.94F, 0.94F, 0.97F};
  float inactive[]{0.53F, 0.57F, 0.62F};
  XPLMDrawString(heading, left + 20, top - 44, "Connection", nullptr, xplmFont_Proportional);
  XPLMDrawString(heading, left + 20, top - 157, "Shared Cockpit", nullptr, xplmFont_Proportional);
  for (std::size_t i = 0; i < buttons.size(); ++i) {
    const auto& button = buttons[i];
    if (i >= static_cast<std::size_t>(Action::B738Fmc) && !self.enabled_[i]) continue;
    const int x = left + button.x;
    const int y = top - button.y;
    XPLMDrawTranslucentDarkBox(x, y, x + button.width, y - kButtonHeight);
    const char* label = button.label;
    if (i == static_cast<std::size_t>(Action::Copy)) label = self.copyLabel_.c_str();
    if (i == static_cast<std::size_t>(Action::Transfer)) label = self.transferLabel_;
    if (i == static_cast<std::size_t>(Action::Accept)) label = self.acceptLabel_;
    if (i == static_cast<std::size_t>(Action::LeaveFormation)) label = self.formationLabel_;
    XPLMDrawString(self.enabled_[i] ? heading : inactive, x + 8, y - 19, label, nullptr, xplmFont_Proportional);
  }
  int y = top - 305;
  int width = right - left - 40;
  for (const auto& line : self.lines_) {
    XPLMDrawString(body, left + 20, y, line.c_str(), &width, xplmFont_Proportional);
    y -= 23;
    if (y < bottom + 20) break;
  }
}

int NativeWindow::mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon) {
  auto& self = *static_cast<NativeWindow*>(refcon);
  if (status != xplm_MouseDown) return 1;
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  x -= left;
  y = top - y;
  for (std::size_t i = 0; i < buttons.size(); ++i) {
    const auto& button = buttons[i];
    if (self.enabled_[i] && x >= button.x && x < button.x + button.width &&
        y >= button.y && y < button.y + kButtonHeight) {
      self.onAction_(static_cast<Action>(i));
      break;
    }
  }
  return 1;
}
}
