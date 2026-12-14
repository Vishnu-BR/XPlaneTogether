#include "protocol/Packet.hpp"

#include "core/Crc32.hpp"

#include <cstring>
#include <limits>

namespace xpt::protocol {
namespace {

constexpr std::size_t kHeaderSize = 32;

template <typename T>
void put(std::vector<std::byte>& out, T value) {
  static_assert(std::is_integral_v<T>);
  using U = std::make_unsigned_t<T>;
  U u = static_cast<U>(value);
  for (std::size_t i = 0; i < sizeof(T); ++i) {
    const auto shift = (sizeof(T) - i - 1u) * 8u;
    out.push_back(static_cast<std::byte>((u >> shift) & static_cast<U>(0xFFu)));
  }
}

template <typename T>
bool get(std::span<const std::byte> bytes, std::size_t& offset, T& value) {
  static_assert(std::is_integral_v<T>);
  if (offset + sizeof(T) > bytes.size()) return false;
  using U = std::make_unsigned_t<T>;
  U result = 0;
  for (std::size_t i = 0; i < sizeof(T); ++i) {
    result = static_cast<U>((result << 8u) | static_cast<std::uint8_t>(bytes[offset++]));
  }
  value = static_cast<T>(result);
  return true;
}

void fail(DecodeError* error, std::string text) {
  if (error) error->message = std::move(text);
}

}

std::vector<std::byte> encodePacket(const Packet& packet) {
  if (packet.payload.size() > kMaxPayloadBytes) return {};
  std::vector<std::byte> out;
  out.reserve(kHeaderSize + packet.payload.size());
  put(out, kMagic);
  put(out, kProtocolVersion);
  put(out, static_cast<std::uint8_t>(packet.kind));
  put(out, packet.flags);
  put(out, packet.sequence);
  put(out, packet.ownershipEpoch);
  put(out, packet.monotonicNanos);
  put(out, static_cast<std::uint32_t>(packet.payload.size()));
  put(out, crc32(packet.payload));
  out.insert(out.end(), packet.payload.begin(), packet.payload.end());
  return out;
}

std::optional<Packet> decodePacket(std::span<const std::byte> bytes, DecodeError* error) {
  if (bytes.size() < kHeaderSize) { fail(error, "packet shorter than header"); return std::nullopt; }
  std::size_t offset = 0;
  std::uint32_t magic = 0;
  std::uint16_t version = 0;
  std::uint8_t kind = 0;
  Packet packet;
  std::uint32_t payloadSize = 0;
  std::uint32_t checksum = 0;
  if (!get(bytes, offset, magic) || !get(bytes, offset, version) || !get(bytes, offset, kind) ||
      !get(bytes, offset, packet.flags) || !get(bytes, offset, packet.sequence) ||
      !get(bytes, offset, packet.ownershipEpoch) || !get(bytes, offset, packet.monotonicNanos) ||
      !get(bytes, offset, payloadSize) || !get(bytes, offset, checksum)) {
    fail(error, "malformed header"); return std::nullopt;
  }
  if (magic != kMagic) { fail(error, "bad magic"); return std::nullopt; }
  if (version != kProtocolVersion) { fail(error, "unsupported protocol version"); return std::nullopt; }
  if (kind < static_cast<std::uint8_t>(MessageKind::Hello) ||
      kind > static_cast<std::uint8_t>(MessageKind::SecondaryRouteSnapshot)) {
    fail(error, "unknown message kind"); return std::nullopt;
  }
  if (payloadSize > kMaxPayloadBytes || offset + payloadSize != bytes.size()) {
    fail(error, "invalid payload length"); return std::nullopt;
  }
  packet.kind = static_cast<MessageKind>(kind);
  packet.payload.assign(bytes.begin() + static_cast<std::ptrdiff_t>(offset), bytes.end());
  if (crc32(packet.payload) != checksum) { fail(error, "payload checksum mismatch"); return std::nullopt; }
  return packet;
}

bool SequenceTracker::accept(std::uint32_t sequence, std::uint64_t timestampNanos,
                             std::uint64_t nowNanos, std::chrono::nanoseconds maxAge) {
  const auto age = nowNanos >= timestampNanos ? nowNanos - timestampNanos : 0;
  if (age > static_cast<std::uint64_t>(maxAge.count())) return false;
  return accept(sequence);
}

bool SequenceTracker::accept(std::uint32_t sequence) noexcept {
  if (!initialized_) { initialized_ = true; newest_ = sequence; return true; }
  const auto delta = sequence - newest_;
  if (delta == 0 || delta >= 0x80000000u) return false;
  newest_ = sequence;
  return true;
}

void SequenceTracker::reset() noexcept { initialized_ = false; newest_ = 0; }

}
