#include "shared_cockpit/SharedFlight.hpp"

#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace xpt::shared_cockpit {
namespace {
using namespace std::chrono_literals;
using Link = session::CockpitLink;
using Phase = session::CockpitPhase;
using Kind = protocol::MessageKind;
using Clock = std::chrono::steady_clock;

bool parked(const protocol::AircraftState& pose) {
  const auto& v = pose.linearVelocityMps;
  return pose.onGround && std::hypot(v[0], v[1], v[2]) <= 2.0F;
}
bool nearby(const protocol::AircraftState& a, const protocol::AircraftState& b) {
  const double north = (a.latitudeDeg - b.latitudeDeg) * 111320.0;
  const double east = std::remainder(a.longitudeDeg - b.longitudeDeg, 360.0) * 111320.0 *
                      std::cos(a.latitudeDeg * std::numbers::pi / 180.0);
  return std::hypot(east, north) <= 1000.0 && std::abs(a.altitudeMslM - b.altitudeMslM) <= 60.0;
}
}

SharedFlight::SharedFlight(network::SeparateSession& transport) : transport_(transport) {
  nextId_ = std::random_device{}();
  for (const auto& binding : simulator_.bindings())
    XPLMRegisterCommandHandler(binding.ref, commandHandler, 1, this);
}

SharedFlight::~SharedFlight() {
  for (const auto& binding : simulator_.bindings())
    XPLMUnregisterCommandHandler(binding.ref, commandHandler, 1, this);
  recover();
}

bool SharedFlight::readyToJoin() const {
  return local_ && remote_ && parked(*local_) && parked(*remote_) && nearby(*local_, *remote_);
}

void SharedFlight::send(std::optional<protocol::CockpitSignal> signal) {
  if (signal && !transport_.sendCockpit(protocol::encodeCockpitSignal(*signal), generation_)) {
    link_.reset();
    recover();
    notice_ = "Cockpit session queue was unavailable.";
  }
}

void SharedFlight::action(CockpitAction action) {
  if (!connected_) return;
  const auto now = Clock::now();
  notice_.clear();
  switch (action) {
    case CockpitAction::Invite:
      if (link_.phase() != Phase::Independent) break;
      if (!readyToJoin() || simulator_.airframe().empty()) {
        notice_ = "Park the same stock aircraft at the same airport first.";
        break;
      }
      if (++nextId_ == 0) ++nextId_;
      send(link_.invite(nextId_, simulator_.airframe(), now));
      break;
    case CockpitAction::Accept:
      if (link_.phase() != Phase::InviteReceived) break;
      if (!readyToJoin() || !simulator_.canMirror() || simulator_.airframe() != link_.airframe()) {
        notice_ = "Load the exact aircraft variant, park near your peer, then accept.";
        break;
      }
      send(link_.answer(true, now));
      break;
    case CockpitAction::Leave:
      send(link_.leave());
      recover();
      break;
    case CockpitAction::Transfer:
      send(link_.transferAction(now));
      break;
    case CockpitAction::Reclaim:
      send(link_.reclaim());
      simulator_.returnControls();
      controls_.reset();
      break;
    case CockpitAction::DeclineTransfer:
      send(link_.declineTransfer(now));
      break;
  }
}

void SharedFlight::handle(network::TimedCockpitPacket message, Link::Time now) {
  const auto& packet = message.packet;
  if (packet.kind == Kind::SessionControl) {
    const auto signal = protocol::decodeCockpitSignal(packet);
    if (!signal) return;
    if (signal->verb == Link::Verb::Accept && signal->cockpit == link_.id() &&
        link_.phase() == Phase::InviteSent && (!readyToJoin() || simulator_.airframe() != link_.airframe())) {
      send(link_.leave());
      notice_ = "Cockpit invite ended because the host aircraft moved or changed.";
      return;
    }
    const auto previous = link_.phase();
    send(link_.receive(*signal, now));
    if (previous != link_.phase() && link_.phase() == Phase::Independent) recover();
    return;
  }
  const auto id = protocol::cockpitId(packet.payload);
  if (!id || id != link_.id() || packet.ownershipEpoch != link_.epoch()) return;
  const auto body = std::span<const std::byte>(packet.payload).subspan(4);
  if (packet.kind == Kind::StateSnapshot && link_.receivingPose()) {
    auto snapshot = protocol::decodeCockpitSnapshot(body);
    if (!snapshot || !local_ || snapshot->pose.icaoType != local_->icaoType ||
        (!simulator_.mirroring() && (!parked(snapshot->pose) || !parked(*local_) || !nearby(snapshot->pose, *local_))))
      return;
    if (link_.phase() == Phase::GuestPreparing) {
      if (simulator_.airframe() != link_.airframe() || !simulator_.beginGuest(*local_)) {
        send(link_.leave());
        recover();
        notice_ = "X-Plane could not reserve the guest aircraft position override.";
        return;
      }
      simulator_.mirror(*snapshot);
      send(link_.guestReady(now));
      if (!link_.receivingPose()) return;
    }
    lastSnapshot_ = now;
    pose_.push({message.receivedAt, snapshot->pose});
    snapshot_ = std::move(snapshot);
  } else if (packet.kind == Kind::SystemsSnapshot && link_.phase() == Phase::Guest &&
             now - message.receivedAt <= 500ms) {
    if (auto systems = protocol::decodeCockpitSystems(body)) simulator_.mirrorSystems(*systems);
  } else if (packet.kind == Kind::FlightControls && now - message.receivedAt <= 250ms &&
             link_.acceptsRemoteControls(id, packet.ownershipEpoch)) {
    if (auto controls = protocol::decodeFlightControls(body)) {
      if (!controls_) firstInput_ = now;
      controls_ = std::move(controls);
      link_.remoteControlsReceived(now);
    }
  } else if (packet.kind == Kind::CockpitCommand && link_.phase() == Phase::Host &&
             now >= nextCommand_ && body.size() == 1) {
    const auto command = static_cast<protocol::CockpitCommand>(std::to_integer<unsigned>(body.front()));
    if (simulator_.applyCommand(command)) nextCommand_ = now + 55ms;
  }
}

void SharedFlight::update(const network::SessionView& session,
                          const std::optional<protocol::AircraftState>& local,
                          std::optional<protocol::AircraftState> remote, Link::Time now) {
  if (generation_ != session.generation || session.phase != network::SessionPhase::Connected) {
    if (link_.phase() != Phase::Independent || simulator_.mirroring() || simulator_.remotePilot()) reset(true);
    generation_ = session.generation;
  }
  connected_ = session.phase == network::SessionPhase::Connected;
  if (!connected_) return;
  local_ = local;
  remote_ = std::move(remote);
  for (int i = 0; i < 32; ++i) {
    auto message = transport_.receiveCockpit();
    if (!message) break;
    if (message->generation == generation_) handle(std::move(*message), now);
  }

  if (link_.phase() == Phase::Guest && now - lastSnapshot_ > 1500ms) {
    send(link_.leave());
    recover();
    notice_ = "Host state timed out. Your original flight was restored.";
  }
  const bool wasInCockpit = link_.phase() != Phase::Independent;
  send(link_.tick(now));
  if (wasInCockpit && link_.phase() == Phase::Independent) recover();

  if (link_.publishingPose() && local_ && now >= nextSnapshot_) {
    nextSnapshot_ = now + 50ms;
    const auto payload = protocol::encodeCockpitSnapshot(simulator_.capture(*local_));
    if (!payload.empty()) transport_.sendCockpit(
        protocol::cockpitPacket(Kind::StateSnapshot, link_.id(), link_.epoch(), payload), generation_);
  }
  if (link_.phase() == Phase::Host && now >= nextSystems_) {
    nextSystems_ = now + 100ms;
    const auto payload = protocol::encodeCockpitSystems(simulator_.captureSystems());
    transport_.sendCockpit(protocol::cockpitPacket(Kind::SystemsSnapshot, link_.id(), link_.epoch(), payload), generation_);
  }

  if (simulator_.mirroring() && snapshot_) {
    if (auto view = pose_.sample(now)) snapshot_->pose = std::move(*view);
    simulator_.mirror(*snapshot_, link_.guestFlying());
  }
  if (link_.phase() == Phase::Guest && link_.guestFlying() && now >= nextControls_) {
    nextControls_ = now + 25ms;
    const auto payload = protocol::encodeFlightControls(simulator_.controls());
    transport_.sendCockpit(protocol::cockpitPacket(Kind::FlightControls, link_.id(), link_.epoch(), payload), generation_);
  }
  if (link_.phase() == Phase::Host && link_.guestFlying() && controls_) {
    const float blend = std::clamp(std::chrono::duration<float>(now - firstInput_).count() / 0.5F, 0.0F, 1.0F);
    if (!simulator_.applyControls(*controls_, blend)) {
      send(link_.reclaim());
      notice_ = "Simulator input overrides unavailable. Host has the controls.";
    }
  }
  if (link_.phase() != Phase::Host || !link_.guestFlying()) {
    simulator_.returnControls();
    controls_.reset();
  }
}

int SharedFlight::commandHandler(XPLMCommandRef command, XPLMCommandPhase phase, void* refcon) {
  auto& self = *static_cast<SharedFlight*>(refcon);
  if (self.link_.phase() != Phase::Guest) return 1;
  if (phase == xplm_CommandBegin) {
    for (const auto& binding : self.simulator_.bindings()) {
      if (binding.ref != command) continue;
      const std::array body{static_cast<std::byte>(binding.id)};
      self.transport_.sendCockpit(protocol::cockpitPacket(Kind::CockpitCommand, self.link_.id(),
                                                         self.link_.epoch(), body), self.generation_);
      break;
    }
  }
  return 0;
}

void SharedFlight::recover() {
  simulator_.restore(true);
  snapshot_.reset();
  controls_.reset();
  pose_ = sync::AircraftInterpolator{65ms};
}

void SharedFlight::reset(bool restorePose) {
  if (connected_) {
    if (auto message = link_.leave()) transport_.sendCockpit(protocol::encodeCockpitSignal(*message), generation_);
  }
  link_.reset();
  simulator_.restore(restorePose);
  recover();
  local_.reset();
  remote_.reset();
  notice_.clear();
}

bool SharedFlight::hidePeer() const { return link_.active() || simulator_.mirroring(); }
bool SharedFlight::mirrorsPeer() const { return simulator_.mirroring(); }

std::array<bool, 6> SharedFlight::available() const {
  using P = Phase;
  const auto phase = link_.phase();
  return {connected_ && phase == P::Independent, phase == P::InviteReceived, phase != P::Independent,
          (phase == P::Host && !link_.guestFlying() && !link_.transferPending()) ||
              (phase == P::Guest && (link_.guestFlying() || link_.transferPending() || !link_.controlsRequested())),
          phase == P::Host, phase == P::Guest && link_.transferPending()};
}

const char* SharedFlight::transferLabel() const {
  if (link_.phase() == Phase::Host) return "Offer controls";
  if (link_.guestFlying()) return "Return controls";
  if (link_.transferPending()) return "Accept controls";
  return "Request controls";
}

std::string SharedFlight::status() const {
  switch (link_.phase()) {
    case Phase::Independent: return "Shared cockpit: Separate Aircraft";
    case Phase::InviteSent: return "Shared cockpit: invitation sent";
    case Phase::InviteReceived: return "Shared cockpit invite: " + link_.airframe().substr(link_.airframe().rfind('/') + 1);
    case Phase::HostPreparing: return "Shared cockpit: waiting for guest to apply aircraft state";
    case Phase::GuestPreparing: return "Shared cockpit: waiting for host aircraft state";
    case Phase::GuestReady: return "Shared cockpit: waiting for host confirmation";
    case Phase::Host:
      if (link_.guestFlying()) return "Shared cockpit: you host, guest is flying";
      if (link_.transferPending()) return "Shared cockpit: waiting for guest to accept controls";
      if (link_.controlsRequested()) return "Shared cockpit: guest requests controls";
      return "Shared cockpit: you host and fly";
    case Phase::Guest:
      if (link_.guestFlying()) return "Shared cockpit: you fly, your peer hosts";
      if (link_.transferPending()) return "Shared cockpit: your peer offers flight controls";
      if (link_.controlsRequested()) return "Shared cockpit: waiting for control handoff";
      return "Shared cockpit: your peer hosts and flies";
  }
  return {};
}
}
