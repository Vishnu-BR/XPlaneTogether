#pragma once

#include "networking/SeparateSession.hpp"

#include <XPLMDataAccess.h>
#include <XPLMWeather.h>

namespace xpt::xplane {
struct EnvironmentOptions {
  std::uint32_t cockpit{};
  bool source{};
  bool clock{};
  bool weather{};
  bool operator==(const EnvironmentOptions&) const = default;
};

class EnvironmentSync {
 public:
  EnvironmentSync();
  ~EnvironmentSync();
  EnvironmentSync(const EnvironmentSync&) = delete;
  EnvironmentSync& operator=(const EnvironmentSync&) = delete;

  void update(network::SeparateSession& session, const network::SessionView& view,
              EnvironmentOptions options, const std::optional<protocol::AircraftState>& local,
              network::NetworkTime now);
  void restore();
  [[nodiscard]] bool weatherAvailable() const { return getWeather_ && setWeather_ && eraseWeather_; }

 private:
  [[nodiscard]] std::optional<protocol::SimClock> readClock() const;
  [[nodiscard]] std::optional<protocol::RegionalWeather> readWeather(const protocol::AircraftState& local) const;
  void useClock(const protocol::SimClock& clock, network::NetworkTime now);
  void useWeather(const protocol::RegionalWeather& weather, const protocol::AircraftState& local);
  void releaseClock();
  void releaseWeather();

  using ReadWeather = decltype(&XPLMGetWeatherAtLocation);
  using SetWeather = decltype(&XPLMSetWeatherAtLocation);
  using EraseWeather = decltype(&XPLMEraseWeatherAtLocation);
  ReadWeather getWeather_{};
  SetWeather setWeather_{};
  EraseWeather eraseWeather_{};
  XPLMDataRef seconds_{}, day_{}, systemTime_{}, altitudeAgl_{}, pressure_{};
  struct SavedClock {
    protocol::SimClock time;
    int system{};
    network::NetworkTime started;
  };
  std::optional<SavedClock> savedClock_;
  std::optional<std::pair<double, double>> weatherLocation_;
  std::optional<protocol::RegionalWeather> outgoingWeather_;
  EnvironmentOptions options_;
  std::uint32_t generation_{};
  network::NetworkTime lastReceived_{}, nextSend_{}, nextWeather_{};
};
}
