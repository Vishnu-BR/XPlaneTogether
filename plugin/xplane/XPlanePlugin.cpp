#include "shared_cockpit/XPlaneDatarefs.hpp"
#include "ui/NativeWindow.hpp"

#include <XPLMDataAccess.h>
#include <XPLMMenus.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {
struct PluginState {
  XPLMMenuID menu{};
  int menuItem{-1};
  XPLMFlightLoopID flightLoop{};
  std::unique_ptr<xpt::ui::NativeWindow> window;
  xpt::shared_cockpit::OverrideGuard overrides;
  XPLMDataRef latitude{}; XPLMDataRef longitude{}; XPLMDataRef elevation{}; XPLMDataRef acfPath{};
};
PluginState state;

void menuHandler(void*, void*) { if (state.window) state.window->visible() ? state.window->hide() : state.window->show(); }

float flightLoop(float, float, int, void*) {
  if (!state.window) return -1.0F;
  char aircraftPath[1024]{}; if (state.acfPath) XPLMGetDatab(state.acfPath, aircraftPath, 0, static_cast<int>(sizeof(aircraftPath) - 1));
  std::vector<std::string> lines{
    "Connection", "  Status: Disconnected", "  Transport: Direct WebRTC (no relay configured)", "Flying mode", "  Separate Aircraft", "Shared cockpit", "  Simulation host: This computer", "  Control overrides: Restored / inactive", "Network diagnostics", "  Ping: unavailable (not connected)", "Current aircraft", std::string("  ") + aircraftPath
  };
  if (state.latitude && state.longitude && state.elevation) {
    char position[160]{}; std::snprintf(position, sizeof(position), "  Position: %.5f, %.5f  %.0f m MSL", XPLMGetDatad(state.latitude), XPLMGetDatad(state.longitude), XPLMGetDatad(state.elevation)); lines.emplace_back(position);
  }
  state.window->setLines(std::move(lines)); return -1.0F;
}
}

PLUGIN_API int XPluginStart(char* outName, char* outSignature, char* outDescription) {
  std::snprintf(outName, 256, "%s", "XPlaneTogether"); std::snprintf(outSignature, 256, "%s", "app.xplanetogether.plugin"); std::snprintf(outDescription, 256, "%s", "Direct peer-to-peer multiplayer and shared cockpit for X-Plane 12");
  XPLMDebugString("XPlaneTogether: plugin start\n");
  const auto plugins = XPLMFindPluginsMenu(); state.menuItem = XPLMAppendMenuItem(plugins, "XPlaneTogether", nullptr, 0); state.menu = XPLMCreateMenu("XPlaneTogether", plugins, state.menuItem, menuHandler, nullptr); XPLMAppendMenuItem(state.menu, "Open XPlaneTogether", nullptr, 0);
  return 1;
}

PLUGIN_API void XPluginStop(void) {
  state.overrides.restore(); state.window.reset();
  if (state.menu) XPLMDestroyMenu(state.menu); state.menu = nullptr; XPLMDebugString("XPlaneTogether: plugin stop; simulator overrides restored\n");
}

PLUGIN_API int XPluginEnable(void) {
  state.latitude = XPLMFindDataRef("sim/flightmodel/position/latitude"); state.longitude = XPLMFindDataRef("sim/flightmodel/position/longitude"); state.elevation = XPLMFindDataRef("sim/flightmodel/position/elevation"); state.acfPath = XPLMFindDataRef("sim/aircraft/view/acf_relative_path");
  state.window = std::make_unique<xpt::ui::NativeWindow>();
  if (!state.window->valid()) { XPLMDebugString("XPlaneTogether: failed to create native window\n"); state.window.reset(); return 0; }
  XPLMCreateFlightLoop_t params{}; params.structSize = sizeof(params); params.phase = xplm_FlightLoop_Phase_AfterFlightModel; params.callbackFunc = flightLoop; state.flightLoop = XPLMCreateFlightLoop(&params); XPLMScheduleFlightLoop(state.flightLoop, -1.0F, 1);
  XPLMDebugString("XPlaneTogether: plugin enabled; native window ready\n"); return 1;
}

PLUGIN_API void XPluginDisable(void) {
  if (state.flightLoop) { XPLMDestroyFlightLoop(state.flightLoop); state.flightLoop = nullptr; }
  state.overrides.restore(); state.window.reset();
  XPLMDebugString("XPlaneTogether: plugin disabled; simulator overrides restored\n");
}

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID, int message, void*) {
  if (message == XPLM_MSG_PLANE_CRASHED || message == XPLM_MSG_AIRPLANE_COUNT_CHANGED) state.overrides.restore();
}
