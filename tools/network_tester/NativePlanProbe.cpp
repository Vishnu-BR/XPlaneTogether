// Optional development-only X-Plane plugin for smoke_transition_macos.py --probe.
// Build from the repository root on Apple Silicon with:
// clang++ -std=c++20 -arch arm64 -bundle -undefined dynamic_lookup -DAPL=1 -DXPLM200=1 -DXPLM410=1 \
//   -Idependencies/xpsdk/CHeaders/XPLM tools/network_tester/NativePlanProbe.cpp -o NativePlanProbe.xpl
// Install under a separate temporary plugin folder for the test, then remove it.
#include <XPLMNavigation.h>
#include <XPLMPlugin.h>
#include <XPLMUtilities.h>

#include <array>
#include <cstdio>
#include <cstring>

namespace {
enum class Action { Read, Seed, Restore, Reload };
struct Command { const char* name; Action action; XPLMCommandRef ref; };
std::array<Command, 4> commands{{
    {"xpt_native_probe/read", Action::Read, nullptr},
    {"xpt_native_probe/seed", Action::Seed, nullptr},
    {"xpt_native_probe/restore", Action::Restore, nullptr},
    {"xpt_native_probe/reload", Action::Reload, nullptr},
}};
constexpr char seed[] =
    "I\n1100 Version\nCYCLE 2406\nADEP KPDX\nADES KAST\nNUMENR 2\n"
    "1 KPDX ADEP 31 45.5887 -122.5975\n1 KAST ADES 15 46.1580 -123.8790\n";
std::array<char, 16384> saved;
unsigned int savedSize{};
int savedCount{}, savedIndex{-1};
bool haveSaved{};

void restoreOriginal() {
  if (!haveSaved) return;
  if (savedCount > 0) {
    XPLMLoadFMSFlightPlan(0, saved.data(), savedSize);
    if (savedIndex >= 0 && savedIndex < savedCount) XPLMSetDestinationFMSFlightPlanEntry(0, savedIndex);
  } else {
    for (int index = XPLMCountFMSFlightPlanEntries(0) - 1; index >= 0; --index)
      XPLMClearFMSFlightPlanEntry(0, index);
  }
  haveSaved = false;
}

void report() {
  for (int unit = 0; unit < 2; ++unit) {
    const auto count = XPLMCountFMSFlightPlanEntries(unit);
    const auto active = XPLMGetDestinationFMSFlightPlanEntry(unit);
    char ident[256]{};
    if (active >= 0 && active < count)
      XPLMGetFMSFlightPlanEntryInfo(unit, active, nullptr, ident, nullptr, nullptr, nullptr, nullptr);
    char buffer[256]{};
    std::snprintf(buffer, sizeof(buffer),
                  "XPT native probe unit=%d count=%d active=%d ident=%s legacy_count=%d legacy_active=%d\n",
                  unit, count, active, ident, XPLMCountFMSEntries(), XPLMGetDestinationFMSEntry());
    XPLMDebugString(buffer);
  }
}

int handle(XPLMCommandRef, XPLMCommandPhase phase, void* refcon) {
  if (phase != xplm_CommandBegin) return 1;
  switch (static_cast<Command*>(refcon)->action) {
    case Action::Read:
      report();
      break;
    case Action::Seed:
      if (!haveSaved) {
        savedCount = XPLMCountFMSFlightPlanEntries(0);
        savedIndex = XPLMGetDestinationFMSFlightPlanEntry(0);
        savedSize = XPLMSaveFMSFlightPlan(0, saved.data(), saved.size());
        haveSaved = savedCount == 0 || (savedSize > 1 && savedSize <= saved.size());
      }
      if (haveSaved) XPLMLoadFMSFlightPlan(0, seed, sizeof(seed));
      break;
    case Action::Restore:
      restoreOriginal();
      break;
    case Action::Reload:
      if (!haveSaved) XPLMReloadPlugins();
      break;
  }
  return 1;
}
}

PLUGIN_API int XPluginStart(char* name, char* signature, char* description) {
  std::strcpy(name, "XPlaneTogether Native Flight Test Probe");
  std::strcpy(signature, "app.xplanetogether.localtest.probe");
  std::strcpy(description, "Test-only readback and fixed simulator setup");
  for (auto& command : commands) {
    command.ref = XPLMCreateCommand(command.name, "XPlaneTogether temporary SDK test");
    XPLMRegisterCommandHandler(command.ref, handle, 1, &command);
  }
  return 1;
}
PLUGIN_API int XPluginEnable() { return 1; }
PLUGIN_API void XPluginDisable() { restoreOriginal(); }
PLUGIN_API void XPluginReceiveMessage(XPLMPluginID, int, void*) {}
PLUGIN_API void XPluginStop() {
  for (auto& command : commands) XPLMUnregisterCommandHandler(command.ref, handle, 1, &command);
}
