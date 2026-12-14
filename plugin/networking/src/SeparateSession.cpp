#include "networking/SeparateSession.hpp"

#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <stdexcept>

namespace xpt::network {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
}

SeparateSession::SeparateSession(std::vector<std::string> stunServers)
    : worker_([this, servers = std::move(stunServers)](std::stop_token stop) { run(stop, servers); }) {}

SeparateSession::~SeparateSession() = default;

bool SeparateSession::submit(SessionAction action, std::string code) {
  return code.size() <= kMaxSignalCode && commands_.tryPush({action, std::move(code)});
}

void SeparateSession::publishAircraft(protocol::AircraftState aircraft) {
  outbound_.pushLatest(std::move(aircraft));
}

SessionView SeparateSession::view() const {
  std::scoped_lock lock(viewMutex_);
  return view_;
}

std::optional<sync::TimedAircraftState> SeparateSession::receiveAircraft() { return inbound_.tryPop(); }

void SeparateSession::run(std::stop_token stop, const std::vector<std::string>& stunServers) {
  SessionView current;
  std::unique_ptr<PeerTransport> peer;
  protocol::SequenceTracker remoteSequence;
  std::uint32_t sequence = 0;
  Clock::time_point deadline;
  Clock::time_point nextStats;

  const auto publishView = [&] {
    std::scoped_lock lock(viewMutex_);
    view_ = current;
  };
  const auto reset = [&] {
    current = {.generation = current.generation + 1};
    publishView();
    peer.reset();
    remoteSequence.reset();
    sequence = 0;
    while (inbound_.tryPop()) {}
    (void)outbound_.tryPop();
  };

  while (!stop.stop_requested()) {
    const auto now = Clock::now();
    try {
      if (auto command = commands_.tryPop()) {
        switch (command->action) {
          case SessionAction::Create:
          case SessionAction::Join: {
            reset();
            const bool host = command->action == SessionAction::Create;
            current.phase = host ? SessionPhase::GatheringInvite : SessionPhase::GatheringResponse;
            publishView();
            peer = std::make_unique<PeerTransport>(stunServers);
            if (host) peer->beginInvitation();
            else peer->beginAnswer(command->code);
            deadline = Clock::now() + 10s;
            break;
          }
          case SessionAction::ApplyResponse:
            if (peer && current.phase == SessionPhase::AwaitingResponse &&
                peer->acceptResponse(command->code, &current.error)) {
              current.error.clear();
              current.code.clear();
              current.phase = SessionPhase::Connecting;
              deadline = now + 35s;
            }
            publishView();
            break;
          case SessionAction::Disconnect:
            reset();
            break;
        }
      }

      if (peer && (current.phase == SessionPhase::GatheringInvite ||
                   current.phase == SessionPhase::GatheringResponse)) {
        if (auto code = peer->localCode(now >= deadline)) {
          const bool host = current.phase == SessionPhase::GatheringInvite;
          current.code = std::move(*code);
          current.phase = host ? SessionPhase::AwaitingResponse : SessionPhase::Connecting;
          // Guests may need time to forward the response and get it applied.
          deadline = now + 2min;
          publishView();
        } else if (now > deadline) {
          throw std::runtime_error("Timed out gathering direct ICE candidates");
        }
      }

      if (peer && (current.phase == SessionPhase::Connecting || current.phase == SessionPhase::Connected)) {
        if (now >= nextStats) {
          current.stats = peer->stats();
          nextStats = now + 200ms;
          const auto state = current.stats.state;
          if (state == ConnectionState::Failed || state == ConnectionState::Closed ||
              (current.phase == SessionPhase::Connected && state == ConnectionState::Disconnected)) {
            throw std::runtime_error("Direct connection lost or unavailable");
          }
          if (state == ConnectionState::Connected) current.phase = SessionPhase::Connected;
          publishView();
        }
        if (current.phase == SessionPhase::Connecting && now > deadline)
          throw std::runtime_error("Direct ICE connection timed out");
      }

      if (peer && current.phase == SessionPhase::Connected) {
        if (const auto aircraft = outbound_.tryPop()) {
          protocol::Packet packet;
          packet.kind = protocol::MessageKind::AircraftState;
          packet.sequence = sequence++;
          packet.monotonicNanos = static_cast<std::uint64_t>(
              std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
          packet.payload = protocol::encodeAircraftState(*aircraft);
          if (!packet.payload.empty()) peer->send(Channel::Position, protocol::encodePacket(packet));
        }
        for (int i = 0; i < 64; ++i) {
          auto incoming = peer->receive();
          if (!incoming) break;
          if (incoming->channel != Channel::Position || now - incoming->receivedAt > 500ms) continue;
          const auto packet = protocol::decodePacket(incoming->bytes);
          if (!packet || packet->kind != protocol::MessageKind::AircraftState ||
              packet->flags != 0 || packet->ownershipEpoch != 0) continue;
          auto aircraft = protocol::decodeAircraftState(packet->payload);
          if (aircraft && remoteSequence.accept(packet->sequence))
            inbound_.pushLatest({incoming->receivedAt, std::move(*aircraft)});
        }
      }
    } catch (const std::exception& error) {
      reset();
      current.phase = SessionPhase::Failed;
      current.error = error.what();
      publishView();
    }
    std::this_thread::sleep_for(10ms);
  }
}
}
