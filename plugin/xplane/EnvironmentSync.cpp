#include "xplane/EnvironmentSync.hpp"

#include <XPLMUtilities.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace xpt::xplane {
namespace {
using namespace std::chrono_literals;

bool writable(XPLMDataRef ref) { return ref && XPLMCanWriteDataRef(ref); }

float limited(float input, float low, float high, float fallback = 0) {
  return std::clamp(std::isfinite(input) ? input : fallback, low, high);
}

constexpr auto kWeatherV2 = static_cast<int>(offsetof(XPLMWeatherInfo_t, snow_coverage_pct));
}

EnvironmentSync::EnvironmentSync()
    : getWeather_(reinterpret_cast<ReadWeather>(XPLMFindSymbol("XPLMGetWeatherAtLocation"))),
      setWeather_(reinterpret_cast<SetWeather>(XPLMFindSymbol("XPLMSetWeatherAtLocation"))),
      eraseWeather_(reinterpret_cast<EraseWeather>(XPLMFindSymbol("XPLMEraseWeatherAtLocation"))),
      seconds_(XPLMFindDataRef("sim/time/zulu_time_sec")),
      day_(XPLMFindDataRef("sim/time/zulu_date_days")),
      systemTime_(XPLMFindDataRef("sim/time/use_system_time")),
      altitudeAgl_(XPLMFindDataRef("sim/flightmodel/position/y_agl")),
      pressure_(XPLMFindDataRef("sim/weather/region/qnh_pas")) {}

EnvironmentSync::~EnvironmentSync() { restore(); }

std::optional<protocol::SimClock> EnvironmentSync::readClock() const {
  if (!seconds_ || !day_) return std::nullopt;
  const int day = XPLMGetDatai(day_);
  const auto seconds = XPLMGetDataf(seconds_);
  if (day < 0 || day > 365 || !(seconds >= 0 && seconds < 86400)) return std::nullopt;
  return protocol::SimClock{seconds, static_cast<std::uint32_t>(day)};
}

std::optional<protocol::RegionalWeather> EnvironmentSync::readWeather(const protocol::AircraftState& local) const {
  if (!weatherAvailable() || !altitudeAgl_) return std::nullopt;
  protocol::RegionalWeather result;
  result.latitude = static_cast<float>(local.latitudeDeg);
  result.longitude = static_cast<float>(local.longitudeDeg);
  result.elevationM = static_cast<float>(local.altitudeMslM) - XPLMGetDataf(altitudeAgl_);
  if (!(result.elevationM >= -1500 && result.elevationM <= 10000)) return std::nullopt;
  XPLMWeatherInfo_t info{};
  info.structSize = kWeatherV2;
  info.temperature_alt = info.visibility = std::numeric_limits<float>::quiet_NaN();
  for (auto& layer : info.wind_layers) layer.speed = XPLM_WIND_UNDEFINED_LAYER;
  getWeather_(result.latitude, result.longitude, result.elevationM, &info);
  if (!std::isfinite(info.temperature_alt) || !std::isfinite(info.visibility)) return std::nullopt;
  float pressure = info.pressure_sl;
  if (!(pressure >= 80000 && pressure <= 115000) && pressure_) pressure = XPLMGetDataf(pressure_);
  if (!(pressure >= 80000 && pressure <= 115000)) return std::nullopt;
  result.temperatureC = limited(info.temperature_alt, -100, 75, 15);
  result.pressurePa = pressure;
  result.visibilityM = limited(info.visibility, 0, 250000);
  result.precipitation = limited(info.precip_rate, 0, 1);
  result.ceilingFt = limited(static_cast<float>(local.altitudeMslM / 0.3048 + 5000.0), 10000, 65000);
  // Keep an approximately even sampling of the vertical profile within a compact packet.
  constexpr std::array layerIndices{0, 3, 6, 9, 12};
  for (std::size_t i = 0; i < result.wind.size(); ++i) {
    const auto& wind = info.wind_layers[layerIndices[i]];
    result.wind[i] = {limited(wind.alt_msl, -1500, 25000), limited(wind.speed, -1, 150, -1),
                      limited(wind.direction, 0, 360), limited(wind.gust_speed, 0, 150),
                      limited(wind.shear, 0, 360), limited(wind.turbulence, 0, 1)};
  }
  for (std::size_t i = 0; i < result.clouds.size(); ++i) {
    const auto& cloud = info.cloud_layers[i];
    const auto base = limited(cloud.alt_base, -1500, 25000);
    result.clouds[i] = {limited(cloud.cloud_type, 0, 10), limited(cloud.coverage, 0, 1),
                        base, limited(cloud.alt_top, base, 25000)};
  }
  return result;
}

void EnvironmentSync::useClock(const protocol::SimClock& clock, network::NetworkTime now) {
  if (!writable(seconds_) || !writable(day_) || !writable(systemTime_)) return;
  if (!savedClock_) {
    const auto previous = readClock();
    if (!previous) return;
    savedClock_ = SavedClock{*previous, XPLMGetDatai(systemTime_), now};
    XPLMSetDatai(systemTime_, 0);
  }
  XPLMSetDatai(day_, static_cast<int>(clock.day));
  XPLMSetDataf(seconds_, clock.seconds);
}

void EnvironmentSync::useWeather(const protocol::RegionalWeather& weather, const protocol::AircraftState& local) {
  if (!weatherAvailable()) return;
  const double east = std::remainder(weather.longitude - local.longitudeDeg, 360.0) *
                     std::cos(local.latitudeDeg * std::numbers::pi / 180.0);
  if (std::hypot(weather.latitude - local.latitudeDeg, east) > 0.35) {
    releaseWeather();
    return;
  }
  auto location = std::pair<double, double>{weather.latitude, weather.longitude};
  // Reports belong to the plugin and are replaced at the same coordinates.
  if (weatherLocation_ && *weatherLocation_ != location) releaseWeather();
  XPLMWeatherInfo_t info{};
  info.structSize = kWeatherV2;
  info.temperature_alt = weather.temperatureC;
  info.dewpoint_alt = XPLM_TEMP_UNDEFINED_LAYER;
  info.pressure_sl = weather.pressurePa;
  info.visibility = weather.visibilityM;
  info.precip_rate = weather.precipitation;
  info.radius_nm = 25;
  info.max_altitude_msl_ft = weather.ceilingFt;
  info.troposphere_alt = XPLM_TEMP_UNDEFINED_LAYER;
  info.troposphere_temp = XPLM_TEMP_UNDEFINED_LAYER;
  for (auto& value : info.temp_layers) value = XPLM_TEMP_UNDEFINED_LAYER;
  for (auto& value : info.dewp_layers) value = XPLM_TEMP_UNDEFINED_LAYER;
  for (auto& layer : info.wind_layers) layer.speed = XPLM_WIND_UNDEFINED_LAYER;
  for (std::size_t i = 0; i < weather.wind.size(); ++i) {
    const auto& wind = weather.wind[i];
    info.wind_layers[i] = {wind.altitudeM, wind.speedMps, wind.directionDeg, wind.gustMps, wind.shearDeg, wind.turbulence};
  }
  for (std::size_t i = 0; i < weather.clouds.size(); ++i) {
    const auto& cloud = weather.clouds[i];
    info.cloud_layers[i] = {cloud.type, cloud.coverage, cloud.topM, cloud.baseM};
  }
  setWeather_(location.first, location.second, weather.elevationM, &info);
  weatherLocation_ = location;
}

void EnvironmentSync::releaseClock() {
  if (!savedClock_) return;
  if (writable(seconds_) && writable(day_) && writable(systemTime_) && XPLMGetDatai(systemTime_) == 0) {
    if (savedClock_->system) {
      XPLMSetDatai(systemTime_, savedClock_->system);
    } else {
      const auto elapsed = std::chrono::duration<double>(network::NetworkTime::clock::now() - savedClock_->started).count();
      const double timestamp = savedClock_->time.seconds + elapsed;
      const auto days = static_cast<int>(timestamp / 86400.0);
      XPLMSetDatai(day_, (static_cast<int>(savedClock_->time.day) + days) % 366);
      XPLMSetDataf(seconds_, static_cast<float>(std::fmod(timestamp, 86400.0)));
    }
  }
  savedClock_.reset();
}

void EnvironmentSync::releaseWeather() {
  if (!weatherLocation_) return;
  eraseWeather_(weatherLocation_->first, weatherLocation_->second);
  weatherLocation_.reset();
}

void EnvironmentSync::restore() {
  releaseClock();
  releaseWeather();
  options_ = {};
  outgoingWeather_.reset();
  lastReceived_ = nextSend_ = nextWeather_ = {};
}

void EnvironmentSync::update(network::SeparateSession& session, const network::SessionView& view,
                             EnvironmentOptions options, const std::optional<protocol::AircraftState>& local,
                             network::NetworkTime now) {
  if (view.phase != network::SessionPhase::Connected || !local || !view.peer) options = {};
  if (options_ != options || view.generation != generation_) {
    restore();
    options_ = options;
    generation_ = view.generation;
  }
  if (!options.clock && !options.weather) return;
  if (options.source) {
    if (now < nextSend_) return;
    nextSend_ = now + 2s;
    if (options.weather && now >= nextWeather_) {
      nextWeather_ = now + 20s;
      outgoingWeather_ = readWeather(*local);
    }
    protocol::EnvironmentState state{.cockpit = options.cockpit,
        .clock = options.clock ? readClock() : std::nullopt, .weather = outgoingWeather_};
    if (state.clock || state.weather) session.publishEnvironment({std::move(state), now});
    return;
  }
  if (!view.environment || view.environment->state.cockpit != options.cockpit ||
      now - view.environment->receivedAt > 6s) {
    releaseClock();
    releaseWeather();
    return;
  }
  if (view.environment->receivedAt <= lastReceived_) return;
  lastReceived_ = view.environment->receivedAt;
  if (options.clock && view.environment->state.clock) useClock(*view.environment->state.clock, now);
  else releaseClock();
  if (options.weather && view.environment->state.weather) {
    if (now >= nextWeather_) {
      nextWeather_ = now + 20s;
      useWeather(*view.environment->state.weather, *local);
    }
  } else releaseWeather();
}
}
