#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

namespace xpt::protocol {
namespace {

class Writer {
 public:
  template <typename T> void value(T input) {
    static_assert(std::is_arithmetic_v<T>);
    using U = std::conditional_t<sizeof(T) == 8, std::uint64_t, std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint8_t>>;
    U bits{};
    std::memcpy(&bits, &input, sizeof(T));
    for (std::size_t i = 0; i < sizeof(T); ++i) {
      const auto shift = (sizeof(T) - i - 1u) * 8u;
      bytes.push_back(static_cast<std::byte>((bits >> shift) & static_cast<U>(0xFFu)));
    }
  }
  bool text(const std::string& input) {
    if (input.size() > 255) return false;
    value(static_cast<std::uint8_t>(input.size()));
    for (char c : input) bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
    return true;
  }
  std::vector<std::byte> bytes;
};

class Reader {
 public:
  explicit Reader(std::span<const std::byte> input) : bytes(input) {}
  template <typename T> bool value(T& output) {
    static_assert(std::is_arithmetic_v<T>);
    if (offset + sizeof(T) > bytes.size()) return false;
    using U = std::conditional_t<sizeof(T) == 8, std::uint64_t, std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint8_t>>;
    U bits{};
    for (std::size_t i = 0; i < sizeof(T); ++i) bits = static_cast<U>((bits << 8u) | static_cast<std::uint8_t>(bytes[offset++]));
    std::memcpy(&output, &bits, sizeof(T));
    return true;
  }
  bool text(std::string& output) {
    std::uint8_t length{};
    if (!value(length) || offset + length > bytes.size()) return false;
    output.assign(reinterpret_cast<const char*>(bytes.data() + offset), length);
    offset += length;
    return true;
  }
  [[nodiscard]] bool complete() const { return offset == bytes.size(); }
 private:
  std::span<const std::byte> bytes;
  std::size_t offset{0};
};

bool finite(float value) { return std::isfinite(value); }
bool ratio(float value) { return value >= 0.0F && value <= 1.0F; }

bool validAircraftText(const AircraftState& state) {
  if (state.icaoType.size() > 4 || state.livery.size() > 64) return false;
  for (char c : state.icaoType) {
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
  }
  for (char raw : state.livery) {
    const auto c = static_cast<unsigned char>(raw);
    if (c < 32 || c == 127 || c == '/' || c == '\\') return false;
  }
  return true;
}

bool validAnimation(const AircraftAnimation& a) {
  const auto rotation = [](float rate) { return std::abs(rate) <= 6000.0F; };
  return ratio(a.slats) && ratio(a.reversers) && std::abs(a.noseWheelDeg) <= 180.0F &&
         a.noseDeflectionM >= 0.0F && a.noseDeflectionM <= 3.0F &&
         a.mainDeflectionM >= 0.0F && a.mainDeflectionM <= 3.0F &&
         rotation(a.wheelRadPerSec) && rotation(a.propRadPerSec) &&
         std::all_of(a.engineRadPerSec.begin(), a.engineRadPerSec.end(), rotation) &&
         std::all_of(a.yoke.begin(), a.yoke.end(), [](float v) { return std::abs(v) <= 1.0F; });
}

}

std::vector<std::byte> encodeAircraftAnimation(std::string_view aircraft, const AircraftAnimation& a) {
  if (aircraft.empty() || aircraft.size() > 4 || aircraft.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") !=
      std::string_view::npos || !validAnimation(a)) return {};
  Writer w;
  w.text(std::string(aircraft));
  for (float value : {a.slats, a.reversers, a.noseWheelDeg, a.wheelRadPerSec, a.noseDeflectionM,
                      a.mainDeflectionM, a.propRadPerSec}) w.value(value);
  for (float value : a.yoke) w.value(value);
  for (float value : a.engineRadPerSec) w.value(value);
  return std::move(w.bytes);
}

std::optional<std::pair<std::string, AircraftAnimation>> decodeAircraftAnimation(std::span<const std::byte> payload) {
  Reader r(payload);
  std::string model;
  AircraftAnimation a;
  if (!r.text(model) || model.empty() || model.size() > 4 || model.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") !=
      std::string::npos) return std::nullopt;
  if (!r.value(a.slats) || !r.value(a.reversers) || !r.value(a.noseWheelDeg) || !r.value(a.wheelRadPerSec) ||
      !r.value(a.noseDeflectionM) || !r.value(a.mainDeflectionM) || !r.value(a.propRadPerSec)) return std::nullopt;
  for (auto& value : a.yoke) if (!r.value(value)) return std::nullopt;
  for (auto& value : a.engineRadPerSec) if (!r.value(value)) return std::nullopt;
  if (!r.complete() || !validAnimation(a)) return std::nullopt;
  return std::pair{std::move(model), a};
}

std::vector<std::byte> encodeAircraftState(const AircraftState& s) {
  Writer w;
  w.value(s.latitudeDeg); w.value(s.longitudeDeg); w.value(s.altitudeMslM);
  w.value(s.pitchDeg); w.value(s.rollDeg); w.value(s.headingDeg);
  for (auto v : s.linearVelocityMps) w.value(v);
  for (auto v : s.angularVelocityRadps) w.value(v);
  w.value(s.gearRatio); w.value(s.flapRatio); w.value(s.spoilerRatio); w.value(s.throttleRatio);
  w.value(s.lightBits); w.value(s.engineBits); w.value(static_cast<std::uint8_t>(s.onGround));
  if (!w.text(s.icaoType) || !w.text(s.livery)) return {};
  return std::move(w.bytes);
}

std::optional<AircraftState> decodeAircraftState(std::span<const std::byte> bytes) {
  Reader r(bytes); AircraftState s; std::uint8_t onGround{};
  if (!r.value(s.latitudeDeg) || !r.value(s.longitudeDeg) || !r.value(s.altitudeMslM) ||
      !r.value(s.pitchDeg) || !r.value(s.rollDeg) || !r.value(s.headingDeg)) return std::nullopt;
  for (auto& v : s.linearVelocityMps) if (!r.value(v)) return std::nullopt;
  for (auto& v : s.angularVelocityRadps) if (!r.value(v)) return std::nullopt;
  if (!r.value(s.gearRatio) || !r.value(s.flapRatio) || !r.value(s.spoilerRatio) ||
      !r.value(s.throttleRatio) || !r.value(s.lightBits) || !r.value(s.engineBits) ||
      !r.value(onGround) || !r.text(s.icaoType) || !r.text(s.livery) || !r.complete()) return std::nullopt;
  if (!std::isfinite(s.latitudeDeg) || !std::isfinite(s.longitudeDeg) || !std::isfinite(s.altitudeMslM) ||
      s.latitudeDeg < -90.0 || s.latitudeDeg > 90.0 || s.longitudeDeg < -180.0 || s.longitudeDeg > 180.0 ||
      s.altitudeMslM < -2'000.0 || s.altitudeMslM > 100'000.0 ||
      !finite(s.pitchDeg) || std::abs(s.pitchDeg) > 360 ||
      !finite(s.rollDeg) || std::abs(s.rollDeg) > 360 ||
      !finite(s.headingDeg) || std::abs(s.headingDeg) > 360 || onGround > 1 ||
      !std::all_of(s.linearVelocityMps.begin(), s.linearVelocityMps.end(),
                   [](float speed) { return std::abs(speed) <= 5'000; }) ||
      !std::all_of(s.angularVelocityRadps.begin(), s.angularVelocityRadps.end(),
                   [](float rate) { return std::abs(rate) <= 100; }) ||
      !ratio(s.gearRatio) || !ratio(s.flapRatio) || !ratio(s.spoilerRatio) ||
      !ratio(s.throttleRatio) || !validAircraftText(s)) return std::nullopt;
  s.onGround = onGround != 0;
  return s;
}

std::vector<std::byte> encodeFlightControls(const FlightControls& c) {
  Writer w; w.value(c.pitch); w.value(c.roll); w.value(c.yaw);
  for (auto v : c.throttles) w.value(v);
  for (auto v : c.mixtures) w.value(v);
  for (auto v : c.propellers) w.value(v);
  w.value(c.leftBrake); w.value(c.rightBrake); w.value(c.pitchTrim); w.value(c.rollTrim); w.value(c.yawTrim); w.value(c.collective);
  return std::move(w.bytes);
}

std::optional<FlightControls> decodeFlightControls(std::span<const std::byte> bytes) {
  Reader r(bytes); FlightControls c;
  if (!r.value(c.pitch) || !r.value(c.roll) || !r.value(c.yaw)) return std::nullopt;
  for (auto& v : c.throttles) if (!r.value(v)) return std::nullopt;
  for (auto& v : c.mixtures) if (!r.value(v)) return std::nullopt;
  for (auto& v : c.propellers) if (!r.value(v)) return std::nullopt;
  if (!r.value(c.leftBrake) || !r.value(c.rightBrake) || !r.value(c.pitchTrim) || !r.value(c.rollTrim) || !r.value(c.yawTrim) || !r.value(c.collective) || !r.complete()) return std::nullopt;
  if (!finite(c.pitch) || !finite(c.roll) || !finite(c.yaw) || c.pitch < -1 || c.pitch > 1 || c.roll < -1 || c.roll > 1 || c.yaw < -1 || c.yaw > 1) return std::nullopt;
  if (!std::all_of(c.throttles.begin(), c.throttles.end(), ratio) ||
      !std::all_of(c.mixtures.begin(), c.mixtures.end(), ratio) ||
      !std::all_of(c.propellers.begin(), c.propellers.end(), ratio) ||
      !ratio(c.leftBrake) || !ratio(c.rightBrake) || !ratio(c.collective) ||
      !(std::abs(c.pitchTrim) <= 1) || !(std::abs(c.rollTrim) <= 1) || !(std::abs(c.yawTrim) <= 1))
    return std::nullopt;
  return c;
}

bool validCommand(CockpitCommand command) noexcept {
  const auto value = static_cast<std::uint16_t>(command);
  return value >= static_cast<std::uint16_t>(CockpitCommand::GearToggle) &&
         value <= static_cast<std::uint16_t>(CockpitCommand::AvionicsOff) &&
         command != CockpitCommand::StarterEngage1 && command != CockpitCommand::StarterEngage2;
}

}
