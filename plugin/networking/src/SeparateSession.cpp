#include "networking/SeparateSession.hpp"

#include "protocol/Packet.hpp"
#include "protocol/NativeFlightPlanWire.hpp"
#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <stdexcept>

namespace xpt::network {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Kind = protocol::MessageKind;

std::uint64_t monotonicNanos(Clock::time_point now) {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count());
}

unsigned simulatorMajor(std::uint32_t version) {
  return version >= 100000 ? version / 10000 : version >= 10000 ? version / 1000 : 0;
}

std::optional<std::size_t> snapshotSlot(protocol::MessageKind kind) {
  using Kind = protocol::MessageKind;
  switch (kind) {
    case Kind::SystemsSnapshot: return 0;
    case Kind::B738PanelSnapshot: return 1;
    case Kind::B738LeverSnapshot: return 2;
    case Kind::B738OverheadSnapshot: return 3;
    case Kind::B738Cdu1Snapshot: return 4;
    case Kind::B738Cdu2Snapshot: return 5;
    case Kind::Sf50SystemsSnapshot: return 6;
    case Kind::Sf50RouteSnapshot: return 7;
    case Kind::PanelSnapshot: return 8;
    case Kind::SharedRouteSnapshot: return 9;
    case Kind::SecondaryRouteSnapshot: return 10;
    case Kind::NativePlanPrimary: return 11;
    case Kind::NativePlanSecondary: return 12;
    default: return std::nullopt;
  }
}

std::optional<Channel> forCockpitKind(protocol::MessageKind kind) {
  if (kind == Kind::NativePlanPrimary || kind == Kind::NativePlanSecondary) return Channel::Navigation;
  if (snapshotSlot(kind)) return Channel::Snapshots;
  using Kind = protocol::MessageKind;
  switch (kind) {
    case Kind::SessionControl: return Channel::Session;
    case Kind::CockpitCommand:
    case Kind::B738LeverRequest:
    case Kind::B738SystemsInput:
    case Kind::Sf50Input:
    case Kind::PanelInput: return Channel::CockpitCommands;
    case Kind::FlightControls: return Channel::FlightControls;
    case Kind::StateSnapshot: return Channel::Snapshots;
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
  const bool plan = packet.kind == Kind::NativePlanPrimary || packet.kind == Kind::NativePlanSecondary;
  if (!channel || packet.payload.empty() || packet.payload.size() > (plan ? protocol::kMaxNativePlanPayload : 512))
    return false;
  TimedCockpitPacket timed{std::move(packet), Clock::now(), generation};
  if (*channel == Channel::FlightControls) return controlsOut_.pushLatest(std::move(timed));
  if (const auto slot = snapshotSlot(timed.packet.kind)) return snapshotsOut_[*slot].pushLatest(std::move(timed));
  if (*channel == Channel::Snapshots) return stateOut_.pushLatest(std::move(timed));
  return commandsOut_.tryPush(std::move(timed));
}

std::optional<TimedCockpitPacket> SeparateSession::receiveCockpit() {
  if (auto command = commandsIn_.tryPop()) return command;
  if (auto state = stateIn_.tryPop()) return state;
  if (auto controls = controlsIn_.tryPop()) return controls;
  for (auto& queue : snapshotsIn_) {
    if (auto snapshot = queue.tryPop()) return snapshot;
  }
  return std::nullopt;
}

void SeparateSession::run(std::stop_token stop, const std::vector<std::string>& stunServers) {
  SessionView current;
  std::unique_ptr<PeerTransport> peer;
  std::array<protocol::SequenceTracker, static_cast<std::size_t>(Channel::Count)> remoteSequence;
  std::array<std::uint32_t, static_cast<std::size_t>(Channel::Count)> sequence{};
  protocol::SequenceTracker animationReceive;
  std::uint32_t animationSequence{};
  struct RemoteAnimation {
    std::pair<std::string, protocol::AircraftAnimation> sample;
    Clock::time_point time;
  };
  std::optional<RemoteAnimation> animation;
  std::optional<TimedCockpitPacket> pendingCommand;
  protocol::PilotIdentity identity;
  ConnectionHealth health;
  AircraftDeliveryMeter delivery;
  std::array<std::pair<std::uint64_t, Clock::time_point>, 8> sentProbes{};
  std::size_t nextProbeSlot{};
  Clock::time_point deadline;
  Clock::time_point nextStats, nextProbe, nextHello, lastStats, nextAnimation;

  const auto publishView = [&] {
    std::scoped_lock lock(viewMutex_);
    view_ = current;
  };
  const auto flushQueues = [&] {
    pendingCommand.reset();
    for (auto* queue : {&commandsOut_, &controlsOut_, &stateOut_, &commandsIn_, &controlsIn_, &stateIn_}) {
      while (queue->tryPop()) {}
    }
    for (auto& queue : snapshotsOut_) while (queue.tryPop()) {}
    for (auto& queue : snapshotsIn_) while (queue.tryPop()) {}
    while (inbound_.tryPop()) {}
    (void)outbound_.tryPop();
    (void)environmentOut_.tryPop();
  };
  const auto reset = [&] {
    current = {.generation = current.generation + 1};
    publishView();
    peer.reset();
    for (auto& tracker : remoteSequence) tracker.reset();
    sequence.fill(0);
    animationReceive.reset();
    animationSequence = 0;
    animation.reset();
    health = {};
    delivery = {};
    sentProbes = {};
    nextProbeSlot = 0;
    nextStats = nextProbe = nextHello = lastStats = nextAnimation = {};
    flushQueues();
  };
  const auto sendSession = [&](Kind kind, std::uint64_t timestamp, std::vector<std::byte> body = {}) {
    auto& serial = sequence[static_cast<std::size_t>(Channel::Session)];
    const protocol::Packet packet{.kind = kind, .sequence = serial, .monotonicNanos = timestamp,
                                  .payload = std::move(body)};
    if (!peer || !peer->send(Channel::Session, protocol::encodePacket(packet))) return false;
    ++serial;
    return true;
  };
  const auto clearFlight = [&] {
    ++current.generation;
    current.lastPacket.reset();
    current.delivery.reset();
    current.environment.reset();
    current.code.clear();
    flushQueues();
    delivery = {};
    animation.reset();
  };

  while (!stop.stop_requested()) {
    const auto now = Clock::now();
    try {
      if (auto value = identityOut_.tryPop(); value && !protocol::encodePilotIdentity(*value).empty()) {
        identity = std::move(*value);
        nextHello = {};
      }
      if (auto command = commands_.tryPop()) {
        switch (command->action) {
          case SessionAction::Create:
          case SessionAction::Join: {
            reset();
            const bool host = command->action == SessionAction::Create;
            current.inviter = host;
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
            if (current.phase == SessionPhase::Connected) sendSession(Kind::Goodbye, monotonicNanos(now));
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

      if (peer && (current.phase == SessionPhase::Connecting || current.phase == SessionPhase::Connected ||
                   current.phase == SessionPhase::Reconnecting)) {
        if (peer->reliableOverflow()) throw std::runtime_error("Reliable network queue was overloaded");
        if (now >= nextStats) {
          auto stats = peer->stats();
          if (lastStats != Clock::time_point{}) {
            const double seconds = std::chrono::duration<double>(now - lastStats).count();
            if (stats.bytesSent >= current.stats.bytesSent)
              current.sendKbps = 0.008 * static_cast<double>(stats.bytesSent - current.stats.bytesSent) / seconds;
            if (stats.bytesReceived >= current.stats.bytesReceived)
              current.receiveKbps = 0.008 * static_cast<double>(stats.bytesReceived - current.stats.bytesReceived) / seconds;
          }
          lastStats = now;
          current.stats = std::move(stats);
          current.delivery = delivery.sample(now);
          nextStats = now + 200ms;
          const auto state = current.stats.state;
          if (state == ConnectionState::Failed || state == ConnectionState::Closed)
            throw std::runtime_error("Direct connection closed. Exchange fresh codes to reconnect.");
          if (current.phase == SessionPhase::Connecting && state == ConnectionState::Connected) {
            current.phase = SessionPhase::Connected;
            current.connectedAt = now;
          } else if (current.phase == SessionPhase::Connected &&
                     (state == ConnectionState::Disconnected || health.lost(now))) {
            current.phase = SessionPhase::Reconnecting;
            clearFlight();
            sentProbes = {};
            health.startRecovery(now);
            nextProbe = now;
          } else if (current.phase == SessionPhase::Reconnecting && state == ConnectionState::Connected &&
                     (health.recovered() || (!health.checking() && current.lastPacket)) &&
                     sendSession(Kind::ResumeSeparate, monotonicNanos(now))) {
            current.phase = SessionPhase::Connected;
            ++current.recoveries;
            health.finishRecovery();
            nextHello = now;
          }
          publishView();
        }
        if (current.phase == SessionPhase::Connecting && now > deadline)
          throw std::runtime_error("Direct ICE connection timed out");
        if (current.phase == SessionPhase::Reconnecting && health.expired(now))
          throw std::runtime_error("The direct path did not recover. Exchange fresh codes to reconnect.");
        if (now >= nextProbe) {
          const auto token = monotonicNanos(now);
          if (sendSession(Kind::Ping, token)) {
            sentProbes[nextProbeSlot] = {token, now};
            nextProbeSlot = (nextProbeSlot + 1) % sentProbes.size();
            nextProbe = now + 500ms;
          }
        }
        if (current.phase == SessionPhase::Connected && now >= nextHello &&
            sendSession(Kind::Hello, monotonicNanos(now), protocol::encodePilotIdentity(identity)))
          nextHello = now + 2s;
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
          const auto kind = pendingCommand->packet.kind;
          const auto expiresAfter = kind == protocol::MessageKind::B738LeverRequest ||
                                    kind == protocol::MessageKind::B738SystemsInput ||
                                    kind == protocol::MessageKind::Sf50Input ||
                                    kind == protocol::MessageKind::PanelInput ? 500ms : 3s;
          if (now - pendingCommand->receivedAt <= expiresAfter &&
              !sendCockpitPacket(*pendingCommand, *forCockpitKind(pendingCommand->packet.kind))) break;
          pendingCommand.reset();
        }
        if (auto controls = controlsOut_.tryPop(); controls && now - controls->receivedAt <= 250ms)
          sendCockpitPacket(*controls, Channel::FlightControls);
        if (auto state = stateOut_.tryPop(); state && now - state->receivedAt <= 250ms)
          sendCockpitPacket(*state, Channel::Snapshots);
        for (auto& queue : snapshotsOut_) {
          if (auto snapshot = queue.tryPop(); snapshot && now - snapshot->receivedAt <= 250ms)
            sendCockpitPacket(*snapshot, *forCockpitKind(snapshot->packet.kind));
        }
        if (const auto environment = environmentOut_.tryPop(); environment && now - environment->receivedAt <= 3s) {
          auto& serial = sequence[static_cast<std::size_t>(Channel::Snapshots)];
          const protocol::Packet packet{.kind = Kind::EnvironmentSnapshot, .sequence = serial,
              .monotonicNanos = monotonicNanos(now), .payload = protocol::encodeEnvironment(environment->state)};
          if (!packet.payload.empty() && peer->send(Channel::Snapshots, protocol::encodePacket(packet))) ++serial;
        }

        if (const auto aircraft = outbound_.tryPop()) {
          if (aircraft->animation && now >= nextAnimation) {
            const protocol::Packet extra{.kind = Kind::AircraftAnimation, .sequence = animationSequence,
                .monotonicNanos = monotonicNanos(now),
                .payload = protocol::encodeAircraftAnimation(aircraft->icaoType, *aircraft->animation)};
            if (!extra.payload.empty() && peer->send(Channel::Position, protocol::encodePacket(extra))) {
              ++animationSequence;
              nextAnimation = now + 65ms;
            }
          }
          protocol::Packet packet;
          packet.kind = protocol::MessageKind::AircraftState;
          auto& serial = sequence[static_cast<std::size_t>(Channel::Position)];
          packet.sequence = serial;
          packet.monotonicNanos = monotonicNanos(now);
          packet.payload = protocol::encodeAircraftState(*aircraft);
          if (!packet.payload.empty() && peer->send(Channel::Position, protocol::encodePacket(packet))) ++serial;
        }
      }
      if (peer && (current.phase == SessionPhase::Connected || current.phase == SessionPhase::Reconnecting)) {
        for (int i = 0; i < 64; ++i) {
          auto incoming = peer->receive();
          if (!incoming) break;
          const auto channel = incoming->channel;
          const auto maxAge = (channel == Channel::Session || channel == Channel::CockpitCommands) ? 3s : 500ms;
          const auto limit = channel == Channel::Navigation ? protocol::kMaxNativePlanPayload + 32 : 544;
          if (now - incoming->receivedAt > maxAge || incoming->bytes.size() > limit) continue;
          auto packet = protocol::decodePacket(incoming->bytes);
          if (!packet || packet->flags != 0) continue;
          if (packet->payload.size() > 512 && packet->kind != Kind::NativePlanPrimary &&
              packet->kind != Kind::NativePlanSecondary) continue;
          auto& tracker = remoteSequence[static_cast<std::size_t>(channel)];
          const auto heard = [&] {
            if (!current.lastPacket || incoming->receivedAt > *current.lastPacket) current.lastPacket = incoming->receivedAt;
          };
          if (channel == Channel::Session && packet->ownershipEpoch == 0 &&
              (packet->kind == Kind::Ping || packet->kind == Kind::Pong || packet->kind == Kind::Goodbye ||
               packet->kind == Kind::Hello || packet->kind == Kind::ResumeSeparate)) {
            if (!tracker.accept(packet->sequence)) continue;
            if (packet->kind == Kind::Hello) {
              if (auto remote = protocol::decodePilotIdentity(packet->payload)) {
                const auto major = simulatorMajor(identity.simulatorVersion);
                const auto remoteMajor = simulatorMajor(remote->simulatorVersion);
                if (major && remoteMajor && major != remoteMajor)
                  throw std::runtime_error("The peer is running a different major X-Plane version.");
                current.peer = std::move(remote);
                health.expectProof(incoming->receivedAt);
                heard();
              }
            } else if (packet->payload.empty()) {
              if (packet->kind == Kind::Goodbye) throw std::runtime_error("Your peer ended the session.");
              if (packet->kind == Kind::Ping) sendSession(Kind::Pong, packet->monotonicNanos);
              if (packet->kind == Kind::Pong && packet->monotonicNanos != 0) {
                const auto probe = std::find_if(sentProbes.begin(), sentProbes.end(), [&](const auto& item) {
                  return item.first == packet->monotonicNanos;
                });
                if (probe != sentProbes.end()) {
                  health.confirmed(probe->second, incoming->receivedAt);
                  *probe = {};
                }
              }
              heard();
              if (packet->kind == Kind::ResumeSeparate && current.phase == SessionPhase::Connected) {
                clearFlight();
                heard();
                publishView();
              }
            }
            continue;
          }
          if (channel == Channel::Position) {
            if (packet->ownershipEpoch != 0) continue;
            if (packet->kind == Kind::AircraftAnimation) {
              if (auto state = protocol::decodeAircraftAnimation(packet->payload);
                  state && current.phase == SessionPhase::Connected && animationReceive.accept(packet->sequence)) {
                animation = RemoteAnimation{std::move(*state), incoming->receivedAt};
                heard();
              }
              continue;
            }
            if (packet->kind != Kind::AircraftState) continue;
            auto aircraft = protocol::decodeAircraftState(packet->payload);
            if (aircraft && tracker.accept(packet->sequence)) {
              heard();
              if (current.phase == SessionPhase::Connected) {
                delivery.observe(packet->sequence, packet->monotonicNanos, incoming->receivedAt);
                if (animation && now - animation->time <= 750ms && aircraft->icaoType == animation->sample.first)
                  aircraft->animation = animation->sample.second;
                inbound_.pushLatest({incoming->receivedAt, std::move(*aircraft)});
              }
            }
          } else if (channel == Channel::Snapshots && packet->kind == Kind::EnvironmentSnapshot &&
                     packet->ownershipEpoch == 0 && tracker.accept(packet->sequence)) {
            if (auto state = protocol::decodeEnvironment(packet->payload);
                state && current.phase == SessionPhase::Connected) {
              current.environment = SessionView::Environment{std::move(*state), incoming->receivedAt};
              heard();
            }
          } else if (forCockpitKind(packet->kind) == channel && tracker.accept(packet->sequence)) {
            heard();
            if (current.phase != SessionPhase::Connected) continue;
            TimedCockpitPacket timed{std::move(*packet), incoming->receivedAt, current.generation};
            if (channel == Channel::FlightControls) controlsIn_.pushLatest(std::move(timed));
            else if (const auto slot = snapshotSlot(timed.packet.kind)) snapshotsIn_[*slot].pushLatest(std::move(timed));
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
