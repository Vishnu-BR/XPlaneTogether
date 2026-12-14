#include "networking/SeparateSession.hpp"

#include "protocol/Packet.hpp"
#include "protocol/StateCodec.hpp"

#include <stdexcept>

namespace xpt::network {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

std::optional<Channel> forCockpitKind(protocol::MessageKind kind) {
  using Kind = protocol::MessageKind;
  switch (kind) {
    case Kind::SessionControl: return Channel::Session;
    case Kind::CockpitCommand:
    case Kind::B738LeverRequest: return Channel::CockpitCommands;
    case Kind::FlightControls: return Channel::FlightControls;
    case Kind::StateSnapshot:
    case Kind::SystemsSnapshot:
    case Kind::B738PanelSnapshot:
    case Kind::B738LeverSnapshot: return Channel::Snapshots;
    default: return std::nullopt;
  }
}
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

bool SeparateSession::sendCockpit(protocol::Packet packet, std::uint32_t generation) {
  const auto channel = forCockpitKind(packet.kind);
  if (!channel || packet.payload.empty() || packet.payload.size() > 512) return false;
  TimedCockpitPacket timed{std::move(packet), Clock::now(), generation};
  if (*channel == Channel::FlightControls) return controlsOut_.pushLatest(std::move(timed));
  if (timed.packet.kind == protocol::MessageKind::SystemsSnapshot) return systemsOut_.pushLatest(std::move(timed));
  if (timed.packet.kind == protocol::MessageKind::B738PanelSnapshot) return panelOut_.pushLatest(std::move(timed));
  if (timed.packet.kind == protocol::MessageKind::B738LeverSnapshot) return leverStateOut_.pushLatest(std::move(timed));
  if (*channel == Channel::Snapshots) return stateOut_.pushLatest(std::move(timed));
  return commandsOut_.tryPush(std::move(timed));
}

std::optional<TimedCockpitPacket> SeparateSession::receiveCockpit() {
  if (auto command = commandsIn_.tryPop()) return command;
  if (auto state = stateIn_.tryPop()) return state;
  if (auto systems = systemsIn_.tryPop()) return systems;
  if (auto panel = panelIn_.tryPop()) return panel;
  if (auto levers = leverStateIn_.tryPop()) return levers;
  return controlsIn_.tryPop();
}

void SeparateSession::run(std::stop_token stop, const std::vector<std::string>& stunServers) {
  SessionView current;
  std::unique_ptr<PeerTransport> peer;
  std::array<protocol::SequenceTracker, 5> remoteSequence;
  std::array<std::uint32_t, 5> sequence{};
  std::optional<TimedCockpitPacket> pendingCommand;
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
    for (auto& tracker : remoteSequence) tracker.reset();
    sequence.fill(0);
    pendingCommand.reset();
    for (auto* queue : {&commandsOut_, &controlsOut_, &stateOut_, &systemsOut_, &panelOut_, &leverStateOut_,
                        &commandsIn_, &controlsIn_, &stateIn_, &systemsIn_, &panelIn_, &leverStateIn_}) {
      while (queue->tryPop()) {}
    }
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
        const auto sendCockpitPacket = [&](TimedCockpitPacket& timed, Channel channel) {
          if (timed.generation != current.generation) return true;
          const auto index = static_cast<std::size_t>(channel);
          timed.packet.sequence = sequence[index];
          if (!peer->send(channel, protocol::encodePacket(timed.packet))) return false;
          ++sequence[index];
          return true;
        };
        for (int i = 0; i < 8; ++i) {
          if (!pendingCommand) pendingCommand = commandsOut_.tryPop();
          if (!pendingCommand) break;
          const auto expiresAfter = pendingCommand->packet.kind == protocol::MessageKind::B738LeverRequest ? 500ms : 3s;
          if (now - pendingCommand->receivedAt <= expiresAfter &&
              !sendCockpitPacket(*pendingCommand, *forCockpitKind(pendingCommand->packet.kind))) break;
          pendingCommand.reset();
        }
        if (auto controls = controlsOut_.tryPop(); controls && now - controls->receivedAt <= 250ms)
          sendCockpitPacket(*controls, Channel::FlightControls);
        if (auto state = stateOut_.tryPop(); state && now - state->receivedAt <= 250ms)
          sendCockpitPacket(*state, Channel::Snapshots);
        if (auto systems = systemsOut_.tryPop(); systems && now - systems->receivedAt <= 250ms)
          sendCockpitPacket(*systems, Channel::Snapshots);
        if (auto panel = panelOut_.tryPop(); panel && now - panel->receivedAt <= 250ms)
          sendCockpitPacket(*panel, Channel::Snapshots);
        if (auto leverState = leverStateOut_.tryPop(); leverState && now - leverState->receivedAt <= 250ms)
          sendCockpitPacket(*leverState, Channel::Snapshots);

        if (const auto aircraft = outbound_.tryPop()) {
          protocol::Packet packet;
          packet.kind = protocol::MessageKind::AircraftState;
          packet.sequence = sequence[static_cast<std::size_t>(Channel::Position)]++;
          packet.monotonicNanos = static_cast<std::uint64_t>(
              std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
          packet.payload = protocol::encodeAircraftState(*aircraft);
          if (!packet.payload.empty()) peer->send(Channel::Position, protocol::encodePacket(packet));
        }
        for (int i = 0; i < 64; ++i) {
          auto incoming = peer->receive();
          if (!incoming) break;
          const auto channel = incoming->channel;
          const auto maxAge = (channel == Channel::Session || channel == Channel::CockpitCommands) ? 3s : 500ms;
          if (now - incoming->receivedAt > maxAge || incoming->bytes.size() > 544) continue;
          auto packet = protocol::decodePacket(incoming->bytes);
          if (!packet || packet->flags != 0) continue;
          auto& tracker = remoteSequence[static_cast<std::size_t>(channel)];
          if (channel == Channel::Position) {
            if (packet->kind != protocol::MessageKind::AircraftState || packet->ownershipEpoch != 0) continue;
            auto aircraft = protocol::decodeAircraftState(packet->payload);
            if (aircraft && tracker.accept(packet->sequence))
              inbound_.pushLatest({incoming->receivedAt, std::move(*aircraft)});
          } else if (forCockpitKind(packet->kind) == channel && tracker.accept(packet->sequence)) {
            TimedCockpitPacket timed{std::move(*packet), incoming->receivedAt, current.generation};
            if (channel == Channel::FlightControls) controlsIn_.pushLatest(std::move(timed));
            else if (timed.packet.kind == protocol::MessageKind::SystemsSnapshot) systemsIn_.pushLatest(std::move(timed));
            else if (timed.packet.kind == protocol::MessageKind::B738PanelSnapshot) panelIn_.pushLatest(std::move(timed));
            else if (timed.packet.kind == protocol::MessageKind::B738LeverSnapshot) leverStateIn_.pushLatest(std::move(timed));
            else if (channel == Channel::Snapshots) stateIn_.pushLatest(std::move(timed));
            else if (!commandsIn_.tryPush(std::move(timed))) throw std::runtime_error("Cockpit command queue full");
          }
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
