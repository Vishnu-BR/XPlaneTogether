#include "networking/PeerTransport.hpp"

#include "core/BoundedQueue.hpp"
#include "networking/Base64.hpp"
#include "protocol/Types.hpp"

#include <rtc/rtc.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <iomanip>
#include <mutex>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace xpt::network {
namespace {

using namespace std::chrono_literals;
constexpr std::array kLabels{"position", "controls", "commands", "snapshots", "session", "navigation"};
static_assert(kLabels.size() == static_cast<std::size_t>(Channel::Count));
constexpr std::size_t kMaxMessage = protocol::kMaxPayloadBytes + 32;

std::string randomId() {
  std::random_device source;
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (int i = 0; i < 4; ++i) out << std::setw(8) << static_cast<std::uint32_t>(source());
  return out.str();
}

struct Signaling {
  std::string id;
  rtc::Description description;
};

Signaling parseCode(std::string_view code, char role, rtc::Description::Type type) {
  const auto first = code.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos || code.size() > kMaxSignalCode)
    throw std::invalid_argument("Missing or oversized session code");
  const auto last = code.find_last_not_of(" \t\r\n");
  code = code.substr(first, last - first + 1);
  if (!code.starts_with("XPT1:")) throw std::invalid_argument("Unrecognized session code");
  const auto body = base64Decode(code.substr(5));
  if (!body || body->size() < 41 || !body->starts_with("XPT1\n") ||
      (*body)[5] != role || (*body)[6] != '\n' || (*body)[39] != '\n')
    throw std::invalid_argument(role == 'O' ? "Expected an invitation code" : "Expected a response code");
  const auto id = body->substr(7, 32);
  if (id.find_first_not_of("0123456789abcdef") != std::string::npos)
    throw std::invalid_argument("Invalid session identifier");

  rtc::Description description(body->substr(40), type);
  if (!description.fingerprint() || description.candidates().empty() || !description.hasApplication() ||
      description.mediaCount() != 1)
    throw std::invalid_argument("Session code is missing direct ICE or DTLS information");
  for (const auto& candidate : description.candidates()) {
    if (candidate.type() == rtc::Candidate::Type::Relayed)
      throw std::invalid_argument("Relay candidates are unsupported");
  }
  return {id, std::move(description)};
}

struct Callbacks {
  std::mutex mutex;
  std::array<std::shared_ptr<rtc::DataChannel>, kLabels.size()> channels;
  BoundedQueue<IncomingMessage> control{64};
  BoundedQueue<IncomingMessage> snapshots{32};
  BoundedQueue<IncomingMessage> flightInputs{8};
  BoundedQueue<IncomingMessage> positions{32};
  BoundedQueue<IncomingMessage> navigation{4};
  std::atomic_bool controlOverflow{false};
};

void bindChannel(const std::shared_ptr<Callbacks>& callbacks, std::shared_ptr<rtc::DataChannel> channel) {
  const std::string label = channel->label();
  const auto found = std::find(kLabels.begin(), kLabels.end(), label);
  if (found == kLabels.end()) return;
  const auto index = static_cast<std::size_t>(found - kLabels.begin());
  {
    std::scoped_lock lock(callbacks->mutex);
    if (callbacks->channels[index]) return;
    callbacks->channels[index] = channel;
  }
  channel->onMessage([weak = std::weak_ptr(callbacks), kind = static_cast<Channel>(index)](rtc::message_variant message) {
    auto* bytes = std::get_if<rtc::binary>(&message);
    auto state = weak.lock();
    if (!state || !bytes || bytes->empty() || bytes->size() > kMaxMessage) return;
    IncomingMessage incoming{kind, std::move(*bytes), std::chrono::steady_clock::now()};
    switch (kind) {
      case Channel::Position: state->positions.pushLatest(std::move(incoming)); break;
      case Channel::Navigation: state->navigation.pushLatest(std::move(incoming)); break;
      case Channel::FlightControls: state->flightInputs.pushLatest(std::move(incoming)); break;
      case Channel::Snapshots: state->snapshots.pushLatest(std::move(incoming)); break;
      case Channel::Session:
      case Channel::CockpitCommands:
        if (!state->control.tryPush(std::move(incoming))) state->controlOverflow.store(true);
        break;
      case Channel::Count: break;
    }
  });
}

ConnectionState connectionState(rtc::PeerConnection::State state) {
  using RtcState = rtc::PeerConnection::State;
  switch (state) {
    case RtcState::New: return ConnectionState::New;
    case RtcState::Connecting: return ConnectionState::Connecting;
    case RtcState::Connected: return ConnectionState::Connected;
    case RtcState::Disconnected: return ConnectionState::Disconnected;
    case RtcState::Failed: return ConnectionState::Failed;
    case RtcState::Closed: return ConnectionState::Closed;
  }
  return ConnectionState::Failed;
}
}

struct PeerTransport::Impl {
  explicit Impl(const std::vector<std::string>& stunServers) {
    rtc::Configuration config;
    config.maxMessageSize = kMaxMessage;
    config.disableAutoNegotiation = true;
    for (const auto& server : stunServers) {
      if (!server.starts_with("stun:")) throw std::invalid_argument("Only STUN servers are supported");
      config.iceServers.emplace_back(server);
    }
    peer = std::make_shared<rtc::PeerConnection>(config);
    peer->onDataChannel([weak = std::weak_ptr(callbacks)](std::shared_ptr<rtc::DataChannel> channel) {
      if (auto state = weak.lock()) bindChannel(state, std::move(channel));
    });
  }

  std::shared_ptr<Callbacks> callbacks = std::make_shared<Callbacks>();
  std::shared_ptr<rtc::PeerConnection> peer;
  std::string sessionId;
  char role{};
};

PeerTransport::PeerTransport(std::vector<std::string> stunServers) : impl_(std::make_unique<Impl>(stunServers)) {}
PeerTransport::~PeerTransport() { close(); }

void PeerTransport::beginInvitation() {
  impl_->sessionId = randomId();
  impl_->role = 'O';
  for (std::size_t i = 0; i < kLabels.size(); ++i) {
    rtc::DataChannelInit init;
    if (i <= static_cast<std::size_t>(Channel::FlightControls)) {
      init.reliability.unordered = true;
      init.reliability.maxRetransmits = 0;
    }
    bindChannel(impl_->callbacks, impl_->peer->createDataChannel(kLabels[i], init));
  }
  impl_->peer->setLocalDescription(rtc::Description::Type::Offer);
}

void PeerTransport::beginAnswer(std::string_view invitation) {
  auto parsed = parseCode(invitation, 'O', rtc::Description::Type::Offer);
  impl_->sessionId = std::move(parsed.id);
  impl_->role = 'A';
  impl_->peer->setRemoteDescription(std::move(parsed.description));
  impl_->peer->setLocalDescription(rtc::Description::Type::Answer);
}

std::optional<std::string> PeerTransport::localCode(bool allowIncompleteGathering) const {
  const bool complete = impl_->peer->gatheringState() == rtc::PeerConnection::GatheringState::Complete;
  if (!complete && !allowIncompleteGathering) return std::nullopt;
  auto description = impl_->peer->localDescription();
  if (!description) return std::nullopt;
  if (description->candidates().empty()) {
    if (complete) throw std::runtime_error("ICE found no direct candidates");
    return std::nullopt;
  }
  description->endCandidates();
  auto code = "XPT1:" + base64Encode(std::string("XPT1\n") + impl_->role + "\n" +
                                     impl_->sessionId + "\n" + description->generateSdp());
  if (code.size() > kMaxSignalCode) throw std::runtime_error("Generated session code is oversized");
  return code;
}

namespace {
template <typename Begin>
std::optional<std::string> gather(PeerTransport& peer, Begin begin, std::chrono::seconds timeout,
                                  std::string* error) {
  try {
    begin();
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    do {
      if (auto code = peer.localCode()) return code;
      std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    if (auto code = peer.localCode(true)) return code;
    if (error) *error = "ICE candidate gathering timed out";
  } catch (const std::exception& exception) {
    if (error) *error = exception.what();
  }
  return std::nullopt;
}
}

std::optional<std::string> PeerTransport::createInvitation(std::chrono::seconds timeout, std::string* error) {
  return gather(*this, [this] { beginInvitation(); }, timeout, error);
}

std::optional<std::string> PeerTransport::acceptInvitation(std::string_view invitation, std::chrono::seconds timeout, std::string* error) {
  return gather(*this, [this, invitation] { beginAnswer(invitation); }, timeout, error);
}

bool PeerTransport::acceptResponse(std::string_view response, std::string* error) {
  try {
    auto parsed = parseCode(response, 'A', rtc::Description::Type::Answer);
    if (impl_->role != 'O' || parsed.id != impl_->sessionId)
      throw std::invalid_argument("Response belongs to a different invitation");
    impl_->peer->setRemoteDescription(std::move(parsed.description));
    return true;
  } catch (const std::exception& exception) {
    if (error) *error = exception.what();
    return false;
  }
}

bool PeerTransport::waitConnected(std::chrono::seconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  do {
    const auto state = connectionState(impl_->peer->state());
    if (state == ConnectionState::Connected) return true;
    if (state == ConnectionState::Failed || state == ConnectionState::Closed) return false;
    std::this_thread::sleep_for(10ms);
  } while (std::chrono::steady_clock::now() < deadline);
  return false;
}

bool PeerTransport::send(Channel channel, std::span<const std::byte> bytes) {
  std::shared_ptr<rtc::DataChannel> target;
  {
    std::scoped_lock lock(impl_->callbacks->mutex);
    target = impl_->callbacks->channels.at(static_cast<std::size_t>(channel));
  }
  if (!target || !target->isOpen() || bytes.size() > target->maxMessageSize() ||
      target->bufferedAmount() > kMaxMessage) return false;
  try { target->send(bytes.data(), bytes.size()); }
  catch (const std::exception&) { return false; }
  return true;
}

std::optional<IncomingMessage> PeerTransport::receive() {
  auto& queue = *impl_->callbacks;
  if (auto control = queue.control.tryPop()) return control;
  if (auto input = queue.flightInputs.tryPop()) return input;
  if (auto position = queue.positions.tryPop()) return position;
  if (auto snapshot = queue.snapshots.tryPop()) return snapshot;
  return queue.navigation.tryPop();
}

bool PeerTransport::reliableOverflow() const { return impl_->callbacks->controlOverflow.load(); }

NetworkStats PeerTransport::stats() const {
  const auto& peer = impl_->peer;
  NetworkStats result;
  result.state = connectionState(peer->state());
  result.bytesSent = peer->bytesSent();
  result.bytesReceived = peer->bytesReceived();
  result.rtt = peer->rtt();
  if (auto address = peer->localAddress()) result.localAddress = *address;
  if (auto address = peer->remoteAddress()) result.remoteAddress = *address;
  rtc::Candidate remote;
  if (peer->getSelectedCandidatePair(nullptr, &remote)) {
    if (remote.family() == rtc::Candidate::Family::Ipv4) result.addressFamily = AddressFamily::Ipv4;
    if (remote.family() == rtc::Candidate::Family::Ipv6) result.addressFamily = AddressFamily::Ipv6;
  }
  return result;
}

void PeerTransport::close() {
  auto& queue = *impl_->callbacks;
  queue.positions.close();
  queue.flightInputs.close();
  queue.snapshots.close();
  queue.control.close();
  queue.navigation.close();
  impl_->peer->resetCallbacks();
  impl_->peer->close();
}

void PeerTransport::shutdownRuntime() { rtc::Cleanup().wait(); }
}
