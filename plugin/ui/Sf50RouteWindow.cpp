#include "ui/Sf50RouteWindow.hpp"

#include <XPLMGraphics.h>

#include <algorithm>
#include <string>

namespace xpt::ui {
namespace {
constexpr int kWidth = 420;
constexpr int kHeight = 453;
constexpr std::size_t kRows = 13;
constexpr int kPaginationTop = 417;
constexpr int kPaginationBottom = 441;
constexpr int kPreviousButton = 22;
constexpr int kActiveButton = 136;
constexpr int kNextButton = 278;
constexpr int kButtonWidth = 110;
}

Sf50RouteWindow::Sf50RouteWindow() {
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
    XPLMSetWindowTitle(window_, "XPlaneTogether - Vision Jet Route");
    XPLMSetWindowResizingLimits(window_, kWidth, kHeight, kWidth, kHeight);
  }
}

Sf50RouteWindow::~Sf50RouteWindow() {
  if (window_) XPLMDestroyWindow(window_);
}

void Sf50RouteWindow::update(const std::optional<protocol::Sf50Systems>& systems,
                             const std::optional<protocol::Sf50Route>& route) {
  systems_ = systems;
  if (!route || !route_ || route->first != route_->first || route->total != route_->total) page_ = 0;
  route_ = route;
  if (route_ && page_ * kRows >= route_->legs.size()) page_ = 0;
  if (!systems_ && window_ && XPLMGetWindowIsVisible(window_)) XPLMSetWindowIsVisible(window_, 0);
}

void Sf50RouteWindow::toggle() {
  if (!window_ || !systems_) return;
  const bool show = XPLMGetWindowIsVisible(window_) == 0;
  XPLMSetWindowIsVisible(window_, show);
  if (show) XPLMBringWindowToFront(window_);
}

void Sf50RouteWindow::draw(XPLMWindowID window, void* refcon) {
  const auto& self = *static_cast<Sf50RouteWindow*>(refcon);
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  XPLMDrawTranslucentDarkBox(left, top, right, bottom);
  float body[]{0.94F, 0.94F, 0.97F};
  float active[]{0.39F, 0.88F, 0.77F};
  float inactive[]{0.53F, 0.57F, 0.62F};
  XPLMDrawString(active, left + 22, top - 34, "Host autopilot", nullptr, xplmFont_Proportional);
  std::string modes;
  std::string armed;
  const auto states = self.systems_ ? self.systems_->modes : 0;
  for (std::size_t i = 0; i < protocol::kSf50ApLabels.size(); ++i) {
    const auto mode = (states >> (2 * i)) & 3u;
    if (mode == 0) continue;
    auto& line = mode == 1 ? armed : modes;
    if (!line.empty()) line += " / ";
    line += protocol::kSf50ApLabels[i];
  }
  if (modes.empty()) modes = "No active modes";
  XPLMDrawString(body, left + 22, top - 54, modes.c_str(), nullptr, xplmFont_Proportional);
  if (!armed.empty()) {
    armed = "Armed  " + armed;
    XPLMDrawString(body, left + 22, top - 72, armed.c_str(), nullptr, xplmFont_Proportional);
  }
  XPLMDrawString(active, left + 22, top - 98, "Host G1000 flight plan", nullptr, xplmFont_Proportional);
  if (!self.route_ || self.route_->legs.empty()) {
    XPLMDrawString(body, left + 22, top - 127,
                    self.route_ ? "No active flight plan" : "Waiting for host flight plan", nullptr, xplmFont_Proportional);
    return;
  }

  const auto& route = *self.route_;
  const auto first = self.page_ * kRows;
  const auto last = std::min(first + kRows, route.legs.size());
  const auto summary = std::to_string(route.first + first + 1) + "-" + std::to_string(route.first + last) +
                       " of " + std::to_string(route.total);
  XPLMDrawString(inactive, left + 310, top - 98, summary.c_str(), nullptr, xplmFont_Proportional);
  XPLMDrawString(inactive, left + 66, top - 120, "Waypoint", nullptr, xplmFont_Proportional);
  XPLMDrawString(inactive, left + 234, top - 120, "Altitude (ft)", nullptr, xplmFont_Proportional);
  for (auto i = first; i < last; ++i) {
    const auto y = top - 141 - static_cast<int>(i - first) * 20;
    const auto absolute = route.first + i;
    const bool isActive = absolute == route.active;
    const auto index = std::to_string(absolute + 1);
    const auto& leg = route.legs[i];
    auto name = std::string(leg.ident.data(), leg.ident.size());
    if (name.find_first_not_of(' ') == std::string::npos) name = "Coordinate";
    const auto altitude = leg.feet ? std::to_string(leg.feet) : "-";
    XPLMDrawString(isActive ? active : inactive, left + 22, y, index.c_str(), nullptr, xplmFont_Proportional);
    XPLMDrawString(isActive ? active : body, left + 66, y, name.c_str(), nullptr, xplmFont_Proportional);
    XPLMDrawString(isActive ? active : body, left + 234, y, altitude.c_str(), nullptr, xplmFont_Proportional);
    if (isActive) XPLMDrawString(active, left + 320, y, "Active leg", nullptr, xplmFont_Proportional);
  }
  const auto button = [left, top](int x, const char* name, float* color) {
    XPLMDrawTranslucentDarkBox(left + x, top - kPaginationTop, left + x + kButtonWidth, top - kPaginationBottom);
    XPLMDrawString(color, left + x + 8, top - kPaginationTop - 16, name, nullptr, xplmFont_Proportional);
  };
  button(kPreviousButton, "Previous", self.page_ ? active : inactive);
  button(kActiveButton, "Active leg", route.active != protocol::kSf50Unavailable ? active : inactive);
  button(kNextButton, "Next", last < route.legs.size() ? active : inactive);
}

int Sf50RouteWindow::mouse(XPLMWindowID window, int x, int y, XPLMMouseStatus status, void* refcon) {
  if (status != xplm_MouseDown) return 1;
  auto& self = *static_cast<Sf50RouteWindow*>(refcon);
  if (!self.route_) return 1;
  int left{}, top{}, right{}, bottom{};
  XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  x -= left;
  y = top - y;
  if (y < kPaginationTop || y >= kPaginationBottom) return 1;
  const auto hit = [x](int button) { return x >= button && x < button + kButtonWidth; };
  const auto& route = *self.route_;
  if (hit(kPreviousButton) && self.page_ > 0) --self.page_;
  else if (hit(kNextButton) && (self.page_ + 1) * kRows < route.legs.size()) ++self.page_;
  else if (hit(kActiveButton) && route.active >= route.first &&
           static_cast<std::size_t>(route.active - route.first) < route.legs.size())
    self.page_ = (route.active - route.first) / kRows;
  return 1;
}
}
