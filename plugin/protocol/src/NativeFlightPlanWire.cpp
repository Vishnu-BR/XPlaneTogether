#include "protocol/NativeFlightPlanWire.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <string_view>

namespace xpt::protocol {
namespace {
constexpr unsigned kMaxWaypoints = 100;
constexpr std::size_t kHeaderBytes = 10;

bool token(std::string_view value) {
  return !value.empty() && value.size() <= kFlightPlanIdentLength &&
         value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+_.()") == std::string_view::npos;
}

std::span<const std::string_view> words(std::string_view line, std::array<std::string_view, 7>& scratch) {
  std::size_t count{};
  for (;;) {
    const auto first = line.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) break;
    if (count == scratch.size()) return {};
    line.remove_prefix(first);
    const auto end = line.find_first_of(" \t\r");
    scratch[count++] = line.substr(0, end);
    if (end == std::string_view::npos) break;
    line.remove_prefix(end);
  }
  return std::span<const std::string_view>(scratch).first(count);
}

template<class Number>
bool number(std::string_view text, Number& out) {
  if (text.empty() || text.size() > 24) return false;
  if (text.starts_with('+')) text.remove_prefix(1);
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, out);
  return result.ec == std::errc{} && result.ptr == end;
}

bool decimal(std::string_view text, double minimum, double maximum) {
  double value{};
  return number(text, value) && value >= minimum && value <= maximum;
}

bool validDocument(std::string_view text) {
  if (text.empty()) return true;  // An explicit empty plan clears the guest route.
  if (text.size() > kMaxFlightPlanBytes || std::any_of(text.begin(), text.end(), [](unsigned char c) {
        return c != '\r' && c != '\n' && c != '\t' && (c < 32 || c > 126);
      })) return false;
  bool opened = false;
  bool version = false;
  bool cycle = false;
  std::optional<unsigned> legs;
  unsigned read{};
  unsigned fields{};
  constexpr std::array<std::string_view, 12> keys{
      "ADEP", "DEP", "DEPRWY", "SID", "SIDTRANS", "ADES", "DES", "DESRWY", "STAR", "STARTRANS", "APP", "APPTRANS"};
  while (!text.empty()) {
    const auto newline = text.find('\n');
    const auto line = text.substr(0, newline);
    text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
    if (line.size() > 180) return false;
    std::array<std::string_view, 7> tokens{};
    const auto row = words(line, tokens);
    if (row.empty()) {
      if (line.find_first_not_of(" \t\r") != std::string_view::npos) return false;
      continue;
    }
    if (!opened) {
      if (row.size() != 1 || (row[0] != "I" && row[0] != "A")) return false;
      opened = true;
    } else if (!version) {
      if (row.size() != 2 || row[0] != "1100" || row[1] != "Version") return false;
      version = true;
    } else if (!cycle) {
      unsigned cycleNumber{};
      if (row.size() != 2 || row[0] != "CYCLE" || row[1].size() != 4 || !number(row[1], cycleNumber)) return false;
      cycle = true;
    } else if (!legs) {
      if (row.size() != 2) return false;
      if (row[0] == "NUMENR") {
        unsigned count{};
        if (!number(row[1], count) || count > kMaxWaypoints) return false;
        legs = count;
      } else {
        const auto key = std::find(keys.begin(), keys.end(), row[0]);
        if (key == keys.end() || !token(row[1])) return false;
        const auto bit = 1u << static_cast<unsigned>(key - keys.begin());
        if (fields & bit) return false;
        fields |= bit;
      }
    } else {
      if (read >= *legs || row.size() != 6 || !token(row[1]) || !token(row[2])) return false;
      unsigned type{};
      if (!number(row[0], type) || (type != 1 && type != 2 && type != 3 && type != 11 && type != 28) ||
          !decimal(row[3], -2000, 65000) || !decimal(row[4], -90, 90) || !decimal(row[5], -180, 180))
        return false;
      ++read;
    }
  }
  return cycle && legs && *legs == read;
}

void append(std::vector<std::byte>& bytes, float value) {
  const auto bits = std::bit_cast<std::uint32_t>(value);
  for (int shift : {24, 16, 8, 0}) bytes.push_back(static_cast<std::byte>((bits >> shift) & 255u));
}

float read(std::span<const std::byte> bytes) {
  std::uint32_t bits{};
  for (const auto byte : bytes.first(4)) bits = (bits << 8) | std::to_integer<std::uint32_t>(byte);
  return std::bit_cast<float>(bits);
}

bool valid(const NativeFlightPlan& plan) {
  if (!validDocument(plan.document) || plan.destinationIdent.size() > kFlightPlanIdentLength ||
      !(std::abs(plan.destinationLatitude) <= 90) || !(std::abs(plan.destinationLongitude) <= 180)) return false;
  if (plan.destination == kFlightPlanNoDestination) return plan.destinationIdent.empty();
  return !plan.document.empty() && plan.destination < kMaxWaypoints &&
         std::all_of(plan.destinationIdent.begin(), plan.destinationIdent.end(), [](unsigned char c) {
           return c >= 32 && c <= 126;
         });
}
}

std::vector<std::byte> encodeNativeFlightPlan(const NativeFlightPlan& plan) {
  if (!valid(plan)) return {};
  std::vector<std::byte> bytes{std::byte{plan.destination}, static_cast<std::byte>(plan.destinationIdent.size())};
  bytes.reserve(kHeaderBytes + plan.destinationIdent.size() + plan.document.size());
  append(bytes, plan.destinationLatitude);
  append(bytes, plan.destinationLongitude);
  for (char c : plan.destinationIdent) bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  for (char c : plan.document) bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  return bytes;
}

std::optional<NativeFlightPlan> decodeNativeFlightPlan(std::span<const std::byte> body) {
  if (body.size() < kHeaderBytes || body.size() > kMaxNativePlanPayload - 4) return std::nullopt;
  const auto length = std::to_integer<std::size_t>(body[1]);
  if (length > kFlightPlanIdentLength || body.size() < kHeaderBytes + length ||
      body.size() - kHeaderBytes - length > kMaxFlightPlanBytes) return std::nullopt;
  const auto* text = reinterpret_cast<const char*>(body.data() + kHeaderBytes);
  NativeFlightPlan plan;
  plan.destination = std::to_integer<std::uint8_t>(body[0]);
  plan.destinationIdent.assign(text, length);
  plan.document.assign(text + length, body.size() - kHeaderBytes - length);
  plan.destinationLatitude = read(body.subspan(2));
  plan.destinationLongitude = read(body.subspan(6));
  if (!valid(plan)) return std::nullopt;
  return plan;
}
}
