#include "networking/PeerTransport.hpp"

#include "core/BoundedQueue.hpp"
#include "networking/Base64.hpp"

#include <rtc/rtc.hpp>

#include <array>
#include <condition_variable>
#include <iomanip>
#include <map>
#include <mutex>
#include <random>
#include <sstream>

namespace xpt::network {
namespace {
constexpr std::array<std::pair<Channel, const char*>, 5> kChannels{{
  {Channel::Position, "position"}, {Channel::FlightControls, "controls"}, {Channel::CockpitCommands, "commands"},
  {Channel::Snapshots, "snapshots"}, {Channel::Session, "session"}}};

std::string randomId() {
  std::random_device source; std::ostringstream out; out << std::hex << std::setfill('0');
  for (int i = 0; i < 4; ++i) out << std::setw(8) << source();
  return out.str();
}
std::optional<Channel> channelFromLabel(const std::string& label) {
  for (const auto& [channel, name] : kChannels) if (label == name) return channel;
  return std::nullopt;
}
std::string makeCode(char type, const std::string& session, const rtc::Description& description) {
  return "XPT1:" + base64Encode(std::string("XPT1\n") + type + "\n" + session + "\n" + static_cast<std::string>(description));
}
struct ParsedCode { char type; std::string session; std::string sdp; };
std::optional<ParsedCode> parseCode(std::string_view code) {
  if (!code.starts_with("XPT1:")) return std::nullopt;
  auto decoded = base64Decode(code.substr(5)); if (!decoded || !decoded->starts_with("XPT1\n")) return std::nullopt;
  const auto typeEnd = decoded->find('\n', 5); if (typeEnd == std::string::npos || typeEnd != 6) return std::nullopt;
  const auto sessionEnd = decoded->find('\n', typeEnd + 1); if (sessionEnd == std::string::npos) return std::nullopt;
  const char type = (*decoded)[5]; if (type != 'O' && type != 'A') return std::nullopt;
  const auto session = decoded->substr(typeEnd + 1, sessionEnd - typeEnd - 1); if (session.size() != 32) return std::nullopt;
  return ParsedCode{type, session, decoded->substr(sessionEnd + 1)};
}
}

struct PeerTransport::Impl {
  explicit Impl(const std::vector<std::string>& stunServers) : incoming(1024) {
    rtc::Configuration config; for (const auto& server : stunServers) config.iceServers.emplace_back(server);
    config.iceTransportPolicy = rtc::TransportPolicy::All; config.disableFingerprintVerification = false;
    peer = std::make_shared<rtc::PeerConnection>(config);
    peer->onStateChange([this](rtc::PeerConnection::State next) {
      { std::scoped_lock lock(mutex); state = convert(next); } changed.notify_all();
    });
    peer->onGatheringStateChange([this](rtc::PeerConnection::GatheringState next) {
      if (next == rtc::PeerConnection::GatheringState::Complete) {
        auto completed = peer->localDescription();
        std::scoped_lock lock(mutex);
        if (completed) localDescription = std::move(*completed);
        gatheringComplete = true;
        changed.notify_all();
      }
    });
    peer->onLocalDescription([this](rtc::Description description) {
      std::scoped_lock lock(mutex); localDescription = std::move(description); changed.notify_all();
    });
    peer->onDataChannel([this](std::shared_ptr<rtc::DataChannel> channel) { bindChannel(std::move(channel)); });
  }

  static ConnectionState convert(rtc::PeerConnection::State input) {
    switch (input) {
      case rtc::PeerConnection::State::New: return ConnectionState::New;
      case rtc::PeerConnection::State::Connecting: return ConnectionState::Connecting;
      case rtc::PeerConnection::State::Connected: return ConnectionState::Connected;
      case rtc::PeerConnection::State::Disconnected: return ConnectionState::Disconnected;
      case rtc::PeerConnection::State::Failed: return ConnectionState::Failed;
      case rtc::PeerConnection::State::Closed: return ConnectionState::Closed;
    }
    return ConnectionState::Failed;
  }

  void createChannels() {
    for (const auto& [kind, label] : kChannels) {
      rtc::DataChannelInit init;
      if (kind == Channel::Position || kind == Channel::FlightControls) { init.reliability.unordered = true; init.reliability.maxRetransmits = 0; }
      bindChannel(peer->createDataChannel(label, init));
    }
  }

  void bindChannel(std::shared_ptr<rtc::DataChannel> channel) {
    const auto kind = channelFromLabel(channel->label()); if (!kind) { channel->close(); return; }
    channel->onMessage([this, kind = *kind](rtc::message_variant message) {
      if (auto* binary = std::get_if<rtc::binary>(&message)) incoming.tryPush({kind, std::vector<std::byte>(binary->begin(), binary->end())});
    });
    channel->onError([this](std::string text) { std::scoped_lock lock(mutex); error = std::move(text); });
    std::scoped_lock lock(mutex); channels[*kind] = std::move(channel);
  }

  bool waitForDescription(std::unique_lock<std::mutex>& lock, std::chrono::seconds timeout) {
    return changed.wait_for(lock, timeout, [this] { return gatheringComplete && localDescription.has_value(); });
  }

  std::shared_ptr<rtc::PeerConnection> peer;
  mutable std::mutex mutex;
  std::condition_variable changed;
  std::map<Channel, std::shared_ptr<rtc::DataChannel>> channels;
  BoundedQueue<IncomingMessage> incoming;
  std::optional<rtc::Description> localDescription;
  std::string sessionId;
  std::string error;
  ConnectionState state{ConnectionState::New};
  bool gatheringComplete{false};
};

PeerTransport::PeerTransport(std::vector<std::string> stunServers) : impl_(std::make_unique<Impl>(stunServers)) {}
PeerTransport::~PeerTransport() { close(); }

std::optional<std::string> PeerTransport::createInvitation(std::chrono::seconds timeout, std::string* error) {
  impl_->sessionId = randomId();
  try { impl_->createChannels(); impl_->peer->setLocalDescription(rtc::Description::Type::Offer); }
  catch (const std::exception& e) { if (error) *error = e.what(); return std::nullopt; }
  std::unique_lock lock(impl_->mutex);
  if (!impl_->waitForDescription(lock, timeout)) { if (error) *error = "ICE candidate gathering timed out"; return std::nullopt; }
  return makeCode('O', impl_->sessionId, *impl_->localDescription);
}

std::optional<std::string> PeerTransport::acceptInvitation(std::string_view invitation, std::chrono::seconds timeout, std::string* error) {
  auto parsed = parseCode(invitation); if (!parsed || parsed->type != 'O') { if (error) *error = "invalid invitation code"; return std::nullopt; }
  impl_->sessionId = parsed->session;
  try { impl_->peer->setRemoteDescription(rtc::Description(parsed->sdp, "offer")); }
  catch (const std::exception& e) { if (error) *error = e.what(); return std::nullopt; }
  std::unique_lock lock(impl_->mutex);
  if (!impl_->waitForDescription(lock, timeout)) { if (error) *error = "answer ICE gathering timed out"; return std::nullopt; }
  return makeCode('A', impl_->sessionId, *impl_->localDescription);
}

bool PeerTransport::acceptResponse(std::string_view response, std::string* error) {
  auto parsed = parseCode(response); if (!parsed || parsed->type != 'A' || parsed->session != impl_->sessionId) { if (error) *error = "invalid or unrelated response code"; return false; }
  try { impl_->peer->setRemoteDescription(rtc::Description(parsed->sdp, "answer")); return true; }
  catch (const std::exception& e) { if (error) *error = e.what(); return false; }
}

bool PeerTransport::waitConnected(std::chrono::seconds timeout) {
  std::unique_lock lock(impl_->mutex);
  return impl_->changed.wait_for(lock, timeout, [this] { return impl_->state == ConnectionState::Connected || impl_->state == ConnectionState::Failed || impl_->state == ConnectionState::Closed; }) && impl_->state == ConnectionState::Connected;
}

bool PeerTransport::send(Channel channel, std::span<const std::byte> bytes) {
  std::shared_ptr<rtc::DataChannel> target;
  { std::scoped_lock lock(impl_->mutex); auto it = impl_->channels.find(channel); if (it == impl_->channels.end()) return false; target = it->second; }
  return target->isOpen() && target->send(reinterpret_cast<const rtc::byte*>(bytes.data()), bytes.size());
}
std::optional<IncomingMessage> PeerTransport::receive() { return impl_->incoming.tryPop(); }

NetworkStats PeerTransport::stats() const {
  std::scoped_lock lock(impl_->mutex); NetworkStats out; out.state = impl_->state; out.error = impl_->error;
  out.bytesSent = impl_->peer->bytesSent(); out.bytesReceived = impl_->peer->bytesReceived(); out.rtt = impl_->peer->rtt();
  if (auto address = impl_->peer->localAddress()) out.localAddress = *address; if (auto address = impl_->peer->remoteAddress()) out.remoteAddress = *address;
  return out;
}
void PeerTransport::close() { if (impl_ && impl_->peer && impl_->state != ConnectionState::Closed) { impl_->peer->close(); impl_->incoming.close(); } }
}
