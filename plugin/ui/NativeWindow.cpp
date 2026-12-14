#include "ui/NativeWindow.hpp"

#include <XPLMGraphics.h>

#include <algorithm>

namespace xpt::ui {
NativeWindow::NativeWindow() {
  XPLMCreateWindow_t params{}; params.structSize = sizeof(params); params.left = 100; params.top = 760; params.right = 610; params.bottom = 300;
  params.visible = 0; params.drawWindowFunc = &NativeWindow::draw; params.handleMouseClickFunc = &NativeWindow::mouse; params.refcon = this;
  params.decorateAsFloatingWindow = xplm_WindowDecorationRoundRectangle; params.layer = xplm_WindowLayerFloatingWindows;
  params.contentType = xplm_WindowContentTypeOpenGL;
  window_ = XPLMCreateWindowEx(&params);
  if (window_) { XPLMSetWindowPositioningMode(window_, xplm_WindowPositionFree, -1); XPLMSetWindowTitle(window_, "XPlaneTogether"); }
}
NativeWindow::~NativeWindow() { if (window_) XPLMDestroyWindow(window_); }
void NativeWindow::show() { if (window_) XPLMSetWindowIsVisible(window_, 1); }
void NativeWindow::hide() { if (window_) XPLMSetWindowIsVisible(window_, 0); }
bool NativeWindow::visible() const { return window_ && XPLMGetWindowIsVisible(window_) != 0; }
void NativeWindow::setLines(std::vector<std::string> lines) { lines_ = std::move(lines); }
void NativeWindow::draw(XPLMWindowID window, void* refcon) {
  auto& self = *static_cast<NativeWindow*>(refcon); int left{}, top{}, right{}, bottom{}; XPLMGetWindowGeometry(window, &left, &top, &right, &bottom);
  XPLMDrawTranslucentDarkBox(left, top, right, bottom); float heading[3]{0.35F, 0.85F, 1.0F}; float body[3]{0.9F, 0.9F, 0.92F};
  XPLMDrawString(heading, left + 18, top - 32, const_cast<char*>("XPlaneTogether v0.1.0"), nullptr, xplmFont_Proportional);
  int y = top - 58;
  for (const auto& line : self.lines_) { XPLMDrawString(body, left + 18, y, const_cast<char*>(line.c_str()), nullptr, xplmFont_Proportional); y -= 20; if (y < bottom + 20) break; }
}
int NativeWindow::mouse(XPLMWindowID, int, int, XPLMMouseStatus, void*) { return 1; }
}
