#include "protocol/EnvironmentWire.hpp"

#include <algorithm>
#include <bit>

namespace xpt::protocol {
namespace {
void put(std::vector<std::byte>& out, std::uint32_t value) {
  for (int shift : {24, 16, 8, 0}) out.push_back(static_cast<std::byte>((value >> shift) & 255u));
}
bool bounded(float v, float low, float high) { return v >= low && v <= high; }

constexpr auto kScalar = std::array{
    &RegionalWeather::latitude, &RegionalWeather::longitude, &RegionalWeather::elevationM,
    &RegionalWeather::temperatureC, &RegionalWeather::pressurePa, &RegionalWeather::visibilityM,
    &RegionalWeather::precipitation, &RegionalWeather::ceilingFt};
constexpr auto kWind = std::array{&WindLayer::altitudeM, &WindLayer::speedMps, &WindLayer::directionDeg,
                                 &WindLayer::gustMps, &WindLayer::shearDeg, &WindLayer::turbulence};
constexpr auto kCloud = std::array{&CloudLayer::type, &CloudLayer::coverage, &CloudLayer::baseM, &CloudLayer::topM};
constexpr auto kWeatherBytes =
    4 * (kScalar.size() + RegionalWeather{}.wind.size() * kWind.size() + RegionalWeather{}.clouds.size() * kCloud.size());

bool valid(const SimClock& clock) { return clock.day <= 365 && clock.seconds >= 0 && clock.seconds < 86400; }
bool valid(const RegionalWeather& w) {
  if (!bounded(w.latitude, -90, 90) || !bounded(w.longitude, -180, 180) ||
      !bounded(w.elevationM, -1500, 10000) || !bounded(w.temperatureC, -100, 75) ||
      !bounded(w.pressurePa, 80000, 115000) || !bounded(w.visibilityM, 0, 250000) ||
      !bounded(w.precipitation, 0, 1) || !bounded(w.ceilingFt, 3000, 65000)) return false;
  const auto wind = [](const WindLayer& layer) {
    return bounded(layer.altitudeM, -1500, 25000) && bounded(layer.speedMps, -1, 150) &&
           bounded(layer.directionDeg, 0, 360) && bounded(layer.gustMps, 0, 150) &&
           bounded(layer.shearDeg, 0, 360) && bounded(layer.turbulence, 0, 1);
  };
  const auto cloud = [](const CloudLayer& layer) {
    return bounded(layer.type, 0, 10) && bounded(layer.coverage, 0, 1) &&
           bounded(layer.baseM, -1500, 25000) && bounded(layer.topM, layer.baseM, 25000);
  };
  return std::all_of(w.wind.begin(), w.wind.end(), wind) && std::all_of(w.clouds.begin(), w.clouds.end(), cloud);
}
}

std::vector<std::byte> encodeEnvironment(const EnvironmentState& state) {
  if ((!state.clock && !state.weather) || (state.clock && !valid(*state.clock)) ||
      (state.weather && !valid(*state.weather))) return {};
  std::vector<std::byte> bytes;
  put(bytes, state.cockpit);
  bytes.push_back(static_cast<std::byte>((state.clock ? 1 : 0) | (state.weather ? 2 : 0)));
  if (state.clock) {
    put(bytes, state.clock->day);
    put(bytes, std::bit_cast<std::uint32_t>(state.clock->seconds));
  }
  if (state.weather) {
    for (const auto field : kScalar) put(bytes, std::bit_cast<std::uint32_t>((*state.weather).*field));
    for (const auto& wind : state.weather->wind)
      for (const auto field : kWind) put(bytes, std::bit_cast<std::uint32_t>(wind.*field));
    for (const auto& cloud : state.weather->clouds)
      for (const auto field : kCloud) put(bytes, std::bit_cast<std::uint32_t>(cloud.*field));
  }
  return bytes;
}

std::optional<EnvironmentState> decodeEnvironment(std::span<const std::byte> bytes) {
  if (bytes.size() < 5 || bytes[4] < std::byte{1} || bytes[4] > std::byte{3}) return std::nullopt;
  const bool clock = (bytes[4] & std::byte{1}) != std::byte{};
  const bool weather = (bytes[4] & std::byte{2}) != std::byte{};
  if (bytes.size() != 5 + (clock ? 8u : 0u) + (weather ? kWeatherBytes : 0u)) return std::nullopt;
  std::size_t offset{};
  const auto get = [&] {
    std::uint32_t value{};
    for (int i = 0; i < 4; ++i) value = (value << 8) | std::to_integer<std::uint32_t>(bytes[offset++]);
    return value;
  };
  EnvironmentState state;
  state.cockpit = get();
  ++offset;
  if (clock) {
    const auto day = get();
    state.clock = SimClock{std::bit_cast<float>(get()), day};
    if (!valid(*state.clock)) return std::nullopt;
  }
  if (weather) {
    auto& w = state.weather.emplace();
    for (const auto field : kScalar) w.*field = std::bit_cast<float>(get());
    for (auto& wind : w.wind)
      for (const auto field : kWind) wind.*field = std::bit_cast<float>(get());
    for (auto& cloud : w.clouds)
      for (const auto field : kCloud) cloud.*field = std::bit_cast<float>(get());
    if (!valid(w)) return std::nullopt;
  }
  return state;
}
}
