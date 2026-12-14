#pragma once

#include "protocol/Types.hpp"

#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace xpt::protocol {
enum class Sf50Panel : std::uint8_t {
  Battery2, Generator2, FuelSelectorUp, FuelSelectorDown, ParkingBrake, GearUp, GearDown,
  NavLights, InletHeat, WingHeat, WindowHeat, WindshieldMax, WindshieldHigh,
  BleedFresh, FanUp, FanDown, CabinDumpOn, CabinDumpOff, OxygenMaster, CrewOxygen,
  Ap, Fd, Hdg, Alt, Vnv, Nav, Apr, Level, Yaw, Vs, NoseUp, NoseDown, Flc, BarometerStd,
  Count
};

inline constexpr auto kSf50GpsKeys = std::to_array<std::string_view>({
    "cursor", "fms_inner_up", "fms_inner_down", "fms_outer_up", "fms_outer_down",
    "clr", "ent", "proc", "fpl", "menu", "direct", "crs_sync", "crs_up", "crs_down",
    "baro_up", "baro_down", "com12", "com_inner_up", "com_inner_down", "com_outer_up",
    "com_outer_down", "com_ff", "nav12", "nav_inner_up", "nav_inner_down", "nav_outer_up",
    "nav_outer_down", "nav_ff", "alt_outer_up", "alt_outer_down", "alt_inner_up", "alt_inner_down",
    "hdg_up", "hdg_down", "hdg_sync"
});

struct Sf50Input {
  std::uint8_t panel{};  // 0 is aircraft systems, 1 is the pilot PFD, and 2 is the center MFD.
  std::uint8_t action{};
};

enum class Sf50Switch : std::uint8_t {
  Battery2, Generator2, ParkingBrake, GearDown, Bleed, Fan, Dump, OxygenMaster, CrewOxygen,
  InletHeat, WingHeat, TailHeat, WindowHeat, WindowMax, WindowHigh, YawDamper, Count
};
inline constexpr auto kSf50SwitchCount = static_cast<std::size_t>(Sf50Switch::Count);
inline constexpr std::uint8_t kSf50Unavailable = 255;
inline constexpr auto kSf50ApLabels = std::to_array<std::string_view>({
    "AP", "FD", "HDG", "NAV", "GPS", "ALT", "APR", "GS", "VNV", "VS", "FLC"
});
struct Sf50Systems {
  std::array<std::uint8_t, kSf50SwitchCount> positions;
  std::uint32_t modes{};   // Two bits per mode. 0 is off, 1 armed and 2 active.
  Sf50Systems() { positions.fill(kSf50Unavailable); }
};

inline constexpr std::size_t kSf50RouteLegs = 44;
inline constexpr std::size_t kSf50MaxPlanLegs = 100;
struct Sf50RouteLeg {
  std::array<char, 8> ident{};
  int feet{};
};
struct Sf50Route {
  std::uint8_t first{};
  std::uint8_t total{};
  std::uint8_t active{kSf50Unavailable};
  std::vector<Sf50RouteLeg> legs;
};

[[nodiscard]] std::array<std::byte, 2> encodeSf50Input(Sf50Input input);
[[nodiscard]] std::optional<Sf50Input> decodeSf50Input(std::span<const std::byte> body);
[[nodiscard]] std::vector<std::byte> encodeSf50Systems(const Sf50Systems& systems);
[[nodiscard]] std::optional<Sf50Systems> decodeSf50Systems(std::span<const std::byte> body);
[[nodiscard]] std::vector<std::byte> encodeSf50Route(const Sf50Route& route);
[[nodiscard]] std::optional<Sf50Route> decodeSf50Route(std::span<const std::byte> body);
}
