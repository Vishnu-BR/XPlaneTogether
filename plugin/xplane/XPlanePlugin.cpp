#include "shared_cockpit/XPlaneDatarefs.hpp"
#include "ui/NativeWindow.hpp"

#if XPT_HAS_DATA_CHANNEL
#include "networking/SeparateSession.hpp"
#include "shared_cockpit/SharedFlight.hpp"
#include "ui/B738FmcWindow.hpp"
#include "ui/CockpitRouteWindow.hpp"
#include "ui/Clipboard.hpp"
#include "ui/SettingsWindow.hpp"
#include "xplane/EnvironmentSync.hpp"
#include "xplane/LocalAircraft.hpp"
#endif
#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
#include "multiplayer/RemoteAircraft.hpp"
#include <XPMPMultiplayer.h>
#endif

#include <XPLMMenus.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <numbers>

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using xpt::ui::Action;

struct PluginState {
  XPLMMenuID menu{};
  int menuItem{-1};
  XPLMFlightLoopID flightLoop{};
  std::unique_ptr<xpt::ui::NativeWindow> window;
  xpt::shared_cockpit::OverrideGuard overrides;
#if XPT_HAS_DATA_CHANNEL
  XPLMFlightLoopID preflightLoop{};
  std::unique_ptr<xpt::network::SeparateSession> session;
  std::unique_ptr<xpt::shared_cockpit::SharedFlight> cockpit;
  std::unique_ptr<xpt::ui::B738FmcWindow> fmc;
  std::unique_ptr<xpt::ui::CockpitRouteWindow> routeWindow;
  std::unique_ptr<xpt::ui::SettingsWindow> settingsWindow;
  std::unique_ptr<xpt::xplane::EnvironmentSync> environment;
  xpt::config::Settings settings;
  std::filesystem::path settingsPath;
  std::optional<bool> lastWasInviter;
  bool showDiagnostics{};
  int interpolationDelay{100};
  double framePeriodMs{}, pluginLoopMs{};
  std::unique_ptr<xpt::xplane::LocalAircraft> reader;
  xpt::network::SessionView view;
  xpt::sync::AircraftInterpolator interpolator;
  std::optional<xpt::protocol::AircraftState> localAircraft;
  Clock::time_point nextSample{}, nextView{}, nextDebug{}, lastFlightFrame{};
  std::string feedback;
  std::optional<std::uint32_t> disconnectGeneration;
  std::array<XPLMCommandRef, static_cast<std::size_t>(Action::Count) + 1> commands{};
#endif
#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
  std::unique_ptr<xpt::multiplayer::RemoteAircraft> aircraft;
  std::string modelType, modelLivery, modelStatus;
  bool xpmpInitialized{}, modelsLoaded{}, instanceLogged{};
  Clock::time_point nextModelAttempt{};
#endif
};
PluginState state;
std::array menuActions{Action::Create, Action::Copy, Action::Join, Action::Apply, Action::Disconnect,
                       Action::Invite, Action::Accept, Action::Leave, Action::Transfer, Action::Reclaim,
                       Action::DeclineTransfer, Action::RequestJoin, Action::LeaveFormation, Action::LeaveAirport,
                       Action::B738Fmc, Action::SharedRoute, Action::Diagnostics, Action::Settings, Action::Reconnect};

void log(const std::string& message) {
  XPLMDebugString(("XPlaneTogether: " + message + "\n").c_str());
}

#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
int xpmpPreferences(const char*, const char* key, int defaultValue) {
  const std::string_view item(key);
  if (item == XPMP_CFG_ITM_SUPPORT_REMOTE) return -1;
  if (item == XPMP_CFG_ITM_REPLTEXTURE || item == XPMP_CFG_ITM_REPLDATAREFS) return 0;
  return defaultValue;
}

void initModels() {
  char path[2048]{};
  XPLMGetPluginInfo(XPLMGetMyID(), nullptr, path, nullptr, nullptr);
  const auto resources = std::filesystem::path(path).parent_path().parent_path() / "Resources";
  const char* error = XPMPMultiplayerInit("XPlaneTogether", resources.string().c_str(),
                                         xpmpPreferences, "ZZZZ", "XPT");
  if (*error) {
    state.modelStatus = "XPMP2 initialization failed";
    log(error);
    XPMPMultiplayerCleanup();
    return;
  }
  state.xpmpInitialized = true;
  error = XPMPLoadCSLPackage((resources / "CSL").string().c_str());
  if (*error) log(error);
  state.modelsLoaded = XPMPGetNumberOfInstalledModels() > 0;
  state.modelStatus = state.modelsLoaded ? "" : "No CSL models found in Resources/CSL";
  log("XPMP2 models loaded: " + std::to_string(XPMPGetNumberOfInstalledModels()));
}

void removeTraffic() {
  if (state.aircraft) {
    state.aircraft.reset();
    if (XPMPHasControlOfAIAircraft()) XPMPMultiplayerDisable();
    log("Remote XPMP2 aircraft removed");
  }
  state.modelType.clear();
  state.modelLivery.clear();
  state.instanceLogged = false;
  if (state.modelsLoaded) state.modelStatus.clear();
}

#endif
#if XPT_HAS_DATA_CHANNEL
double distanceMeters(const xpt::protocol::AircraftState& a, const xpt::protocol::AircraftState& b) {
  constexpr double radians = std::numbers::pi / 180.0;
  const double lat = std::sin((b.latitudeDeg - a.latitudeDeg) * radians / 2);
  const double lon = std::sin(std::remainder(b.longitudeDeg - a.longitudeDeg, 360.0) * radians / 2);
  const double h = lat * lat + lon * lon * std::cos(a.latitudeDeg * radians) * std::cos(b.latitudeDeg * radians);
  return 12'742'000.0 * std::asin(std::sqrt(std::clamp(h, 0.0, 1.0)));
}
#endif

#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
void updateTraffic(const xpt::protocol::AircraftState& remote, Clock::time_point now) {
  if (!state.modelsLoaded) return;
  if (!state.localAircraft || distanceMeters(*state.localAircraft, remote) > 100'000.0) {
    removeTraffic();
    state.modelStatus = "Peer is outside the 100 km rendering range";
    return;
  }
  if (state.aircraft && (remote.icaoType != state.modelType || remote.livery != state.modelLivery))
    removeTraffic();
  if (!state.aircraft && now >= state.nextModelAttempt) {
    state.nextModelAttempt = now + 2s;
    try {
      state.aircraft = std::make_unique<xpt::multiplayer::RemoteAircraft>(remote);
      state.modelType = remote.icaoType;
      state.modelLivery = remote.livery;
      const auto model = state.aircraft->GetModelInfo();
      const bool fallback = model.icaoType != remote.icaoType || model.icaoType == "ZZZZ";
      state.modelStatus = "CSL model: " + model.modelName + (fallback ? " (fallback)" : "");
      log(state.modelStatus);
      if (const char* error = XPMPMultiplayerEnable(); *error) log(error);
    } catch (const std::exception& error) {
      state.modelStatus = "Could not create remote CSL aircraft";
      log(error.what());
    }
  }
  if (!state.aircraft) return;
  state.aircraft->setState(remote);
  state.aircraft->label = state.settings.nameTags
      ? (state.view.peer ? state.view.peer->callsign : "XPlaneTogether") : std::string{};
  if (state.aircraft->IsInstanciated() && !state.instanceLogged) {
    state.instanceLogged = true;
    log("Remote XPMP2 aircraft instanced for " + remote.icaoType);
  }
}
#endif

void updateWindow();

#if XPT_HAS_DATA_CHANNEL
bool applySettings(const xpt::config::Settings& settings) {
  const auto version = state.settings.pilot.simulatorVersion;
  state.settings = settings;
  state.settings.pilot.simulatorVersion = version;
  if (!state.settings.rememberPeer) state.settings.rememberedPeer.clear();
  if (state.session) {
    auto identity = state.settings.pilot;
    identity.shareWeather &= state.environment && state.environment->weatherAvailable();
    identity.nativeFlightPlans = state.cockpit && state.cockpit->nativePlanSupported();
    state.session->setIdentity(std::move(identity));
  }
  updateWindow();
  return xpt::config::saveSettings(state.settingsPath, state.settings);
}

std::string decimal(double value) {
  char out[32]{};
  std::snprintf(out, sizeof(out), "%.1f", value);
  return out;
}

std::vector<std::string> diagnosticLines(const std::string& status) {
  using xpt::network::AddressFamily;
  const auto& view = state.view;
  const auto now = Clock::now();
  std::vector<std::string> lines{status};
  if (!view.error.empty()) lines.push_back(view.error.substr(0, 100));
  if (!view.connectedAt) return lines;
  const auto family = view.stats.addressFamily == AddressFamily::Ipv4 ? "IPv4" :
                      view.stats.addressFamily == AddressFamily::Ipv6 ? "IPv6" : "Address family pending";
  const auto up = std::chrono::duration_cast<std::chrono::seconds>(now - *view.connectedAt).count();
  lines.push_back(std::string(family) + "   Connected for " + std::to_string(up) + " s   Recoveries " +
                  std::to_string(view.recoveries));
  const auto ping = view.stats.rtt ? std::to_string(view.stats.rtt->count()) + " ms" : "Waiting for RTT";
  lines.push_back("Round trip  " + ping + "   Interpolation  " + std::to_string(state.interpolationDelay) + " ms");
  lines.push_back("Send  " + decimal(view.sendKbps) + " kbps   Receive  " + decimal(view.receiveKbps) + " kbps");
  if (view.delivery) {
    lines.push_back("Position  " + decimal(view.delivery->updatesHz) + " Hz   Gaps  " +
                    decimal(view.delivery->gapPercent) + "%   Jitter  " + decimal(view.delivery->jitterMs) + " ms");
  } else {
    lines.emplace_back("Waiting for position delivery sample");
  }
  if (view.lastPacket) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - *view.lastPacket).count();
    lines.push_back("Last packet  " + std::to_string(std::max<std::int64_t>(0, ms)) + " ms ago");
  }
  if (view.peer) lines.push_back(view.peer->name + " (" + view.peer->callsign + ")");
  if (state.framePeriodMs > 0)
    lines.push_back("Flight-loop cadence  " + decimal(1000.0 / state.framePeriodMs) + " Hz   Plugin loop  " +
                    decimal(state.pluginLoopMs) + " ms");
  return lines;
}
#endif

void onAction(Action action) {
#if XPT_HAS_DATA_CHANNEL
  using xpt::network::SessionAction;
  using xpt::network::SessionPhase;
  if (!state.session) return;
  if (action == Action::Settings) {
    if (!state.settingsWindow) state.settingsWindow = std::make_unique<xpt::ui::SettingsWindow>(applySettings);
    state.settingsWindow->toggle(state.settings);
    return;
  }
  if (action == Action::Diagnostics) {
    state.showDiagnostics = !state.showDiagnostics;
    updateWindow();
    return;
  }
  if (action == Action::B738Fmc) {
    if (state.cockpit && state.cockpit->b738Fmc().mcpLights) {
      if (!state.fmc) state.fmc = std::make_unique<xpt::ui::B738FmcWindow>([](std::size_t unit, std::size_t key) {
        if (state.cockpit) state.cockpit->b738CduKey(unit, key);
      });
      state.fmc->update(state.cockpit->b738Fmc());
      state.fmc->toggle();
    }
    return;
  }
  if (action == Action::SharedRoute) {
    if (state.cockpit && state.cockpit->routeAvailable()) {
      if (!state.routeWindow) state.routeWindow = std::make_unique<xpt::ui::CockpitRouteWindow>();
      state.routeWindow->update(state.cockpit->routeAvailable(), state.cockpit->sf50Systems(),
                                state.cockpit->sharedRoute(), state.cockpit->secondaryRoute(),
                                state.cockpit->panelReadback());
      state.routeWindow->toggle();
    }
    return;
  }
  if (action >= Action::Invite && action <= Action::LeaveAirport && state.cockpit) {
    const auto actionIndex = static_cast<int>(action) - static_cast<int>(Action::Invite);
    state.cockpit->action(static_cast<xpt::shared_cockpit::CockpitAction>(actionIndex));
    updateWindow();
    return;
  }
  const auto view = state.session->view();
  const auto phase = view.phase;
  state.feedback.clear();
  if (action == Action::Copy) {
    state.feedback = !view.code.empty() && xpt::ui::copyText(view.code)
                         ? "Code copied. Send it privately to your peer."
                         : "No code is available to copy.";
  } else if (action == Action::Disconnect) {
    if (state.session->submit(SessionAction::Disconnect)) {
      if (state.cockpit) state.cockpit->reset(true);
      state.disconnectGeneration = view.generation;
#if XPT_HAS_XPMP2
      removeTraffic();
#endif
      state.interpolator = xpt::sync::AircraftInterpolator{};
      state.feedback = "Disconnecting...";
    }
  } else {
    const bool idle = phase == SessionPhase::Idle || phase == SessionPhase::Failed;
    if ((action == Action::Create || (action == Action::Reconnect && state.lastWasInviter.value_or(false))) && idle) {
      if (state.session->submit(SessionAction::Create)) {
        state.lastWasInviter = true;
        state.feedback = action == Action::Reconnect ? "Gathering a fresh invitation..." : "Starting session...";
      }
    } else if (((action == Action::Join || action == Action::Reconnect) && idle) ||
               (action == Action::Apply && phase == SessionPhase::AwaitingResponse)) {
      const auto input = xpt::ui::pasteText(xpt::network::kMaxSignalCode);
      const bool joining = action != Action::Apply;
      if (!input || !state.session->submit(joining ? SessionAction::Join : SessionAction::ApplyResponse, *input)) {
        state.feedback = "Copy the full peer code into the clipboard first.";
      } else if (joining) state.lastWasInviter = false;
    }
  }
#else
  (void)action;
#endif
  updateWindow();
}

void updateWindow() {
  if (!state.window) return;
#if XPT_HAS_DATA_CHANNEL
  using Phase = xpt::network::SessionPhase;
  const auto phase = state.view.phase;
  const bool idle = phase == Phase::Idle || phase == Phase::Failed;
  std::string status;
  switch (phase) {
    case Phase::Idle: status = "Create a session or copy a friend's invitation and join."; break;
    case Phase::GatheringInvite: status = "Gathering direct candidates for the invitation..."; break;
    case Phase::GatheringResponse: status = "Gathering direct candidates for the response..."; break;
    case Phase::AwaitingResponse: status = "Send your invitation. Copy your friend's response and apply it."; break;
    case Phase::Connecting: status = "Connecting. If you joined, copy and send your response."; break;
    case Phase::Connected: status = "Connected over encrypted WebRTC"; break;
    case Phase::Reconnecting: status = "Direct path interrupted. Trying to resume separate flight..."; break;
    case Phase::Failed: status = "Session ended. Create or join to try again."; break;
  }
  xpt::ui::ActionsEnabled enabled{idle, !state.view.code.empty() && phase != Phase::Connected,
                                idle, phase == Phase::AwaitingResponse, !idle};
  std::vector<std::string> lines;
  enabled[static_cast<std::size_t>(Action::Diagnostics)] = true;
  enabled[static_cast<std::size_t>(Action::Settings)] = true;
  enabled[static_cast<std::size_t>(Action::Reconnect)] = idle && state.lastWasInviter.has_value();
  if (state.cockpit) {
    lines.push_back(state.cockpit->status());
    if (!state.cockpit->notice().empty()) lines.push_back(state.cockpit->notice());
    const auto enabledCockpit = state.cockpit->available();
    std::copy(enabledCockpit.begin(), enabledCockpit.end(),
              enabled.begin() + static_cast<std::size_t>(Action::Invite));
    enabled[static_cast<std::size_t>(Action::B738Fmc)] = state.cockpit->b738Fmc().mcpLights.has_value();
    enabled[static_cast<std::size_t>(Action::SharedRoute)] = state.cockpit->routeAvailable();
  }
  lines.push_back(std::move(status));
  if (idle) lines.push_back("You  " + state.settings.pilot.name + " (" + state.settings.pilot.callsign + ")");
  if (state.view.peer) lines.push_back("Peer  " + state.view.peer->name + " (" + state.view.peer->callsign + ")");
  else if (idle && !state.settings.rememberedPeer.empty()) lines.push_back("Last peer  " + state.settings.rememberedPeer);
  if (!state.view.error.empty()) lines.push_back(state.view.error.substr(0, 100));
  if (!state.feedback.empty()) lines.push_back(state.feedback);
  if (state.localAircraft) lines.push_back("Local aircraft: " + state.localAircraft->icaoType);
  if (phase == Phase::Connected && (!state.cockpit || !state.cockpit->hidePeer())) {
    const auto now = Clock::now();
    const auto remote = !state.interpolator.stale(now) ? state.interpolator.sample(now) : std::nullopt;
    if (state.localAircraft && remote) {
      const auto& local = *state.localAircraft;
      const auto& v = remote->linearVelocityMps;
      const auto relativeFeet = std::lround((remote->altitudeMslM - local.altitudeMslM) / 0.3048);
      const auto heading = std::lround(remote->headingDeg) % 360;
      lines.push_back(remote->icaoType + "  " + decimal(distanceMeters(local, *remote) / 1852.0) + " NM   " +
                      (relativeFeet >= 0 ? "+" : "") + std::to_string(relativeFeet) + " ft   HDG " +
                      std::to_string(heading) + "   GS " + std::to_string(std::lround(std::hypot(v[0], v[2]) / 0.514444)) + " kt");
    } else {
      lines.emplace_back("Waiting for peer aircraft updates");
    }
  }
#if XPT_HAS_XPMP2
  if (!state.modelStatus.empty()) lines.push_back(state.modelStatus);
  if (state.aircraft && state.instanceLogged) lines.emplace_back("Remote aircraft model is instantiated");
#else
  lines.emplace_back("XPMP2 rendering unavailable in this build");
#endif
  const bool response = phase == Phase::Connecting || phase == Phase::Connected;
  if (state.showDiagnostics) lines = diagnosticLines(
      phase == Phase::Reconnecting ? "Recovering the direct path" :
      phase == Phase::Connected ? "Encrypted direct connection" : "Network details");
  state.window->update(std::move(lines), enabled,
                       response ? "Copy response" : "Copy invitation",
                       state.cockpit ? state.cockpit->transferLabel() : "Request controls",
                       state.cockpit ? state.cockpit->acceptLabel() : "Accept cockpit invite",
                       state.cockpit ? state.cockpit->formationLabel() : "Spawn near peer");
#else
  state.window->update({"Networking unavailable in this build"}, {}, "Copy invitation");
#endif
}

void menuHandler(void*, void* item) {
  if (!state.window) return;
  if (item) { onAction(*static_cast<Action*>(item)); return; }
  if (state.window->visible()) state.window->hide();
  else { updateWindow(); state.window->show(); }
}

#if XPT_HAS_DATA_CHANNEL
int commandHandler(XPLMCommandRef, XPLMCommandPhase phase, void* action) {
  if (phase == xplm_CommandBegin) menuHandler(nullptr, action);
  return 1;
}

void registerCommands() {
  constexpr std::array names{"xplanetogether/open", "xplanetogether/create", "xplanetogether/copy",
      "xplanetogether/join", "xplanetogether/apply_response", "xplanetogether/disconnect",
      "xplanetogether/cockpit_invite", "xplanetogether/cockpit_accept", "xplanetogether/cockpit_leave",
      "xplanetogether/cockpit_controls", "xplanetogether/cockpit_reclaim", "xplanetogether/cockpit_decline_controls",
      "xplanetogether/cockpit_request_join", "xplanetogether/leave_formation", "xplanetogether/leave_airport",
      "xplanetogether/b738_fmc", "xplanetogether/vision_jet_route", "xplanetogether/diagnostics", "xplanetogether/settings",
      "xplanetogether/reconnect"};
  constexpr std::array descriptions{"Open XPlaneTogether", "Create XPlaneTogether session",
      "Copy XPlaneTogether code", "Join XPlaneTogether from clipboard",
      "Apply XPlaneTogether response from clipboard", "Disconnect XPlaneTogether session",
      "Invite peer into my cockpit", "Accept shared cockpit invitation", "Decline or leave shared cockpit",
      "Request, offer, accept or return flight controls", "Host emergency reclaim flight controls",
      "Decline shared-cockpit flight controls", "Ask to join your peer's cockpit",
      "Spawn near the peer or leave into formation", "Leave shared cockpit at the nearest airport",
      "Open shared 737 FMC and MCP", "Open shared flight plan and systems", "Toggle network diagnostics",
      "Open XPlaneTogether settings", "Reconnect using fresh peer codes"};
  for (std::size_t i = 0; i < names.size(); ++i) {
    state.commands[i] = XPLMCreateCommand(names[i], descriptions[i]);
    XPLMRegisterCommandHandler(state.commands[i], commandHandler, 1, i == 0 ? nullptr : &menuActions[i - 1]);
  }
}

void unregisterCommands() {
  for (std::size_t i = 0; i < state.commands.size(); ++i) {
    if (!state.commands[i]) continue;
    XPLMUnregisterCommandHandler(state.commands[i], commandHandler, 1, i == 0 ? nullptr : &menuActions[i - 1]);
    state.commands[i] = nullptr;
  }
}
#endif

#if XPT_HAS_DATA_CHANNEL
float beforeFlightModel(float, float, int, void*) {
  if (state.cockpit) state.cockpit->beforePhysics();
  if (state.environment && state.session) {
    xpt::xplane::EnvironmentOptions options;
    if (state.view.peer && !state.disconnectGeneration) {
      options.cockpit = state.cockpit ? state.cockpit->activeCockpit() : 0;
      options.source = options.cockpit ? state.cockpit->hostsCockpit() : state.view.inviter;
      options.clock = state.settings.pilot.shareTime && state.view.peer->shareTime;
      options.weather = state.settings.pilot.shareWeather && state.view.peer->shareWeather &&
                        state.environment->weatherAvailable();
    }
    state.environment->update(*state.session, state.view, options, state.localAircraft, Clock::now());
  }
  return -1.0F;
}
#endif

float flightLoop(float, float, int, void*) {
#if XPT_HAS_DATA_CHANNEL
  if (!state.session) return -1.0F;
  const auto now = Clock::now();
  if (state.lastFlightFrame != Clock::time_point{}) {
    const auto duration = std::chrono::duration<double, std::milli>(now - state.lastFlightFrame).count();
    if (duration > 0 && duration <= 1000.0)
      state.framePeriodMs = state.framePeriodMs > 0 ? state.framePeriodMs + (duration - state.framePeriodMs) / 30.0
                                                   : duration;
  }
  state.lastFlightFrame = now;
  const bool refresh = now >= state.nextView;
  if (refresh) {
    auto view = state.session->view();
    if (state.disconnectGeneration && (view.generation != *state.disconnectGeneration ||
        view.phase == xpt::network::SessionPhase::Idle || view.phase == xpt::network::SessionPhase::Failed))
      state.disconnectGeneration.reset();
    if (view.generation != state.view.generation ||
        (view.phase != xpt::network::SessionPhase::Connected && state.view.phase != view.phase)) {
      state.interpolator = xpt::sync::AircraftInterpolator{};
#if XPT_HAS_XPMP2
      removeTraffic();
      state.nextModelAttempt = {};
#endif
    }
    if (view.phase != state.view.phase) {
      if (view.phase == xpt::network::SessionPhase::Connected) log("Separate Aircraft connected");
      if (view.phase == xpt::network::SessionPhase::Reconnecting) log("Direct path interrupted");
      if (view.phase == xpt::network::SessionPhase::Failed) log("Separate Aircraft session failed: " + view.error);
      state.feedback.clear();
    }
    if (state.settings.rememberPeer && view.peer) {
      const auto label = view.peer->name + " (" + view.peer->callsign + ")";
      if (label != state.settings.rememberedPeer) {
        state.settings.rememberedPeer = label;
        if (!xpt::config::saveSettings(state.settingsPath, state.settings) && state.settings.debugLogging)
          log("Could not save the remembered peer");
      }
    }
    const auto rttMs = view.stats.rtt ? static_cast<double>(view.stats.rtt->count()) : 70.0;
    const auto jitter = view.delivery ? view.delivery->jitterMs : 0.0;
    state.interpolationDelay = state.settings.interpolationMs ? state.settings.interpolationMs :
        static_cast<int>(std::clamp(65.0 + rttMs * .35 + jitter * 3.0, 65.0, 210.0));
    state.interpolator.setDelay(std::chrono::milliseconds(state.interpolationDelay));
    if (state.settings.debugLogging && view.phase == xpt::network::SessionPhase::Connected && now >= state.nextDebug) {
      state.nextDebug = now + 10s;
      log("Network sample  " + decimal(view.sendKbps) + " kbps sent, " + decimal(view.receiveKbps) +
          " kbps received, " + std::to_string(state.interpolationDelay) + " ms interpolation");
    }
    state.view = std::move(view);
    state.nextView = now + 100ms;
  }
  if (now >= state.nextSample) {
    const auto period = std::chrono::microseconds(1'000'000 / state.settings.updateHz);
    state.nextSample = std::max(state.nextSample, now - period) + period;
    state.localAircraft = state.reader->read(now);
    if (state.localAircraft && state.view.phase == xpt::network::SessionPhase::Connected &&
        !state.disconnectGeneration && (!state.cockpit || !state.cockpit->mirrorsPeer()))
      state.session->publishAircraft(*state.localAircraft);
  }
  std::optional<xpt::protocol::AircraftState> remote;
  if (state.view.phase == xpt::network::SessionPhase::Connected && !state.disconnectGeneration) {
    for (int i = 0; i < 32; ++i) {
      auto sample = state.session->receiveAircraft();
      if (!sample) break;
      state.interpolator.push(std::move(*sample));
    }
    if (!state.interpolator.stale(now)) remote = state.interpolator.sample(now);
  }
  if (state.cockpit) state.cockpit->update(state.view, state.localAircraft,
      !state.interpolator.stale(now, 500ms) ? remote : std::nullopt, now);
  if (state.fmc && state.cockpit && refresh) state.fmc->update(state.cockpit->b738Fmc());
  if (state.routeWindow && state.cockpit && refresh)
    state.routeWindow->update(state.cockpit->routeAvailable(), state.cockpit->sf50Systems(),
                              state.cockpit->sharedRoute(), state.cockpit->secondaryRoute(), state.cockpit->panelReadback());
#if XPT_HAS_XPMP2
  if (remote && (!state.cockpit || !state.cockpit->hidePeer())) updateTraffic(*remote, now);
  else removeTraffic();
#endif
  if (refresh && state.window->visible()) updateWindow();
  const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - now).count();
  state.pluginLoopMs += (elapsed - state.pluginLoopMs) / 30.0;
#endif
  return -1.0F;
}

void disablePlugin() {
  if (state.flightLoop) XPLMDestroyFlightLoop(state.flightLoop);
  state.flightLoop = nullptr;
#if XPT_HAS_DATA_CHANNEL
  state.environment.reset();
  if (state.preflightLoop) XPLMDestroyFlightLoop(state.preflightLoop);
  state.preflightLoop = nullptr;
  state.fmc.reset();
  state.routeWindow.reset();
  state.settingsWindow.reset();
  state.cockpit.reset();
  state.session.reset();
  state.reader.reset();
  state.localAircraft.reset();
  state.view = {};
  state.lastFlightFrame = {};
  state.framePeriodMs = state.pluginLoopMs = 0.0;
  state.disconnectGeneration.reset();
  state.interpolator = xpt::sync::AircraftInterpolator{};
#endif
#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
  removeTraffic();
  if (state.xpmpInitialized) XPMPMultiplayerCleanup();
  state.xpmpInitialized = false;
  state.modelsLoaded = false;
#endif
  state.overrides.restore();
  state.window.reset();
}
}

PLUGIN_API int XPluginStart(char* outName, char* outSignature, char* outDescription) {
  std::snprintf(outName, 256, "%s", "XPlaneTogether");
  std::snprintf(outSignature, 256, "%s", "app.xplanetogether.plugin");
  std::snprintf(outDescription, 256, "%s", "Direct peer-to-peer multiplayer for X-Plane 12");
  XPLMEnableFeature("XPLM_USE_NATIVE_PATHS", 1);
  const auto plugins = XPLMFindPluginsMenu();
  state.menuItem = XPLMAppendMenuItem(plugins, "XPlaneTogether", nullptr, 0);
  if (state.menuItem < 0) return 0;
  state.menu = XPLMCreateMenu("XPlaneTogether", plugins, state.menuItem, menuHandler, nullptr);
  if (!state.menu) { XPLMRemoveMenuItem(plugins, state.menuItem); return 0; }
  XPLMAppendMenuItem(state.menu, "Open XPlaneTogether", nullptr, 0);
#if XPT_HAS_DATA_CHANNEL
  XPLMAppendMenuSeparator(state.menu);
  constexpr std::array labels{"Create session", "Copy session code", "Join from clipboard",
      "Apply clipboard response", "Disconnect", "Invite to my cockpit", "Accept cockpit invite",
      "Decline or leave cockpit", "Request, offer or return controls", "Host emergency reclaim", "Decline controls",
      "Ask to join peer", "Spawn near peer / leave into formation", "Leave at airport", "Shared 737 FMC / MCP", "Shared route and systems",
      "Network details", "Settings", "Reconnect"};
  for (std::size_t i = 0; i < labels.size(); ++i)
    XPLMAppendMenuItem(state.menu, labels[i], &menuActions[i], 0);
  registerCommands();
#endif
  log("plugin start");
  return 1;
}

PLUGIN_API void XPluginStop(void) {
  disablePlugin();
#if XPT_HAS_DATA_CHANNEL
  unregisterCommands();
  xpt::network::PeerTransport::shutdownRuntime();
#endif
  if (state.menu) XPLMDestroyMenu(state.menu);
  state.menu = nullptr;
  if (state.menuItem >= 0) XPLMRemoveMenuItem(XPLMFindPluginsMenu(), state.menuItem);
  state.menuItem = -1;
}

PLUGIN_API int XPluginEnable(void) {
  try {
    state.window = std::make_unique<xpt::ui::NativeWindow>(onAction);
    if (!state.window->valid()) throw std::runtime_error("Could not create native window");
#if XPT_HAS_DATA_CHANNEL
    char preferences[512]{};
    XPLMGetPrefsPath(preferences);
    const std::string_view preferencePath(preferences);
    if (!preferencePath.empty()) {
      const std::u8string utf8(preferencePath.begin(), preferencePath.end());
      state.settingsPath = std::filesystem::path(utf8).parent_path() / "XPlaneTogether.ini";
    }
    state.settings = xpt::config::readSettings(state.settingsPath);
    int version{}, sdkVersion{};
    XPLMHostApplicationID hostApplication{};
    XPLMGetVersions(&version, &sdkVersion, &hostApplication);
    state.settings.pilot.simulatorVersion = static_cast<std::uint32_t>(std::max(0, version));
    state.environment = std::make_unique<xpt::xplane::EnvironmentSync>();
    state.session = std::make_unique<xpt::network::SeparateSession>();
    state.reader = std::make_unique<xpt::xplane::LocalAircraft>();
    state.cockpit = std::make_unique<xpt::shared_cockpit::SharedFlight>(*state.session);
    auto identity = state.settings.pilot;
    identity.shareWeather &= state.environment->weatherAvailable();
    identity.nativeFlightPlans = state.cockpit->nativePlanSupported();
    state.session->setIdentity(std::move(identity));
    XPLMCreateFlightLoop_t preflight{};
    preflight.structSize = sizeof(preflight);
    preflight.phase = xplm_FlightLoop_Phase_BeforeFlightModel;
    preflight.callbackFunc = beforeFlightModel;
    state.preflightLoop = XPLMCreateFlightLoop(&preflight);
    if (!state.preflightLoop) throw std::runtime_error("Could not create before-flight-model callback");
    XPLMScheduleFlightLoop(state.preflightLoop, -1.0F, 1);
#endif
#if XPT_HAS_DATA_CHANNEL && XPT_HAS_XPMP2
    initModels();
#endif
    XPLMCreateFlightLoop_t params{};
    params.structSize = sizeof(params);
    params.phase = xplm_FlightLoop_Phase_AfterFlightModel;
    params.callbackFunc = flightLoop;
    state.flightLoop = XPLMCreateFlightLoop(&params);
    if (!state.flightLoop) throw std::runtime_error("Could not create flight loop");
    XPLMScheduleFlightLoop(state.flightLoop, -1.0F, 1);
    updateWindow();
    log("plugin enabled; native window ready");
    return 1;
  } catch (const std::exception& error) {
    log(error.what());
    disablePlugin();
    return 0;
  }
}

PLUGIN_API void XPluginDisable(void) { disablePlugin(); }

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID, int message, void* parameter) {
  if (message == XPLM_MSG_PLANE_CRASHED || message == XPLM_MSG_AIRPLANE_COUNT_CHANGED ||
      ((message == XPLM_MSG_PLANE_LOADED || message == XPLM_MSG_PLANE_UNLOADED) && parameter == nullptr))
    state.overrides.restore();
#if XPT_HAS_DATA_CHANNEL
  if ((message == XPLM_MSG_PLANE_CRASHED || (message == XPLM_MSG_PLANE_UNLOADED && parameter == nullptr)) &&
      state.environment) {
    state.environment->restore();
    state.localAircraft.reset();
  }
  if (message == XPLM_MSG_PLANE_CRASHED && state.cockpit) state.cockpit->reset(false);
  if (message == XPLM_MSG_PLANE_UNLOADED && parameter == nullptr && state.cockpit) state.cockpit->aircraftUnloaded();
  if (message == XPLM_MSG_PLANE_LOADED && parameter == nullptr) {
    state.localAircraft.reset();
    state.nextSample = {};
    if (state.reader) state.reader->reload();
    if (state.cockpit) state.cockpit->aircraftLoaded();
  }
#endif
}
