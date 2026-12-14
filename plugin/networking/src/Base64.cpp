#include "networking/Base64.hpp"

#include <array>
#include <cstdint>

namespace xpt::network {
std::string base64Encode(std::string_view input) {
  static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out; out.reserve((input.size() * 4 + 2) / 3);
  std::uint32_t accumulator = 0; int bits = 0;
  for (unsigned char c : input) {
    accumulator = (accumulator << 8u) | c; bits += 8;
    while (bits >= 6) { bits -= 6; out.push_back(alphabet[(accumulator >> bits) & 0x3Fu]); }
  }
  if (bits > 0) out.push_back(alphabet[(accumulator << (6 - bits)) & 0x3Fu]);
  return out;
}

std::optional<std::string> base64Decode(std::string_view input) {
  std::array<std::int16_t, 256> table{}; table.fill(-1);
  const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  for (std::size_t i = 0; i < alphabet.size(); ++i) table[static_cast<unsigned char>(alphabet[i])] = static_cast<std::int16_t>(i);
  std::string out; out.reserve(input.size() * 3 / 4); std::uint32_t accumulator = 0; int bits = 0;
  for (unsigned char c : input) {
    const int value = table[c]; if (value < 0) return std::nullopt;
    accumulator = (accumulator << 6u) | static_cast<std::uint32_t>(value); bits += 6;
    if (bits >= 8) { bits -= 8; out.push_back(static_cast<char>((accumulator >> bits) & 0xFFu)); }
  }
  if (bits >= 6 || ((accumulator << (8 - bits)) & 0xFFu) != 0) return std::nullopt;
  return out;
}

}
