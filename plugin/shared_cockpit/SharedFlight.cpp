#include "shared_cockpit/SharedFlight.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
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
  recover();
  releaseAircraftBindings();
  for (const auto& binding : simulator_.bindings())
    XPLMUnregisterCommandHandler(binding.ref, commandHandler, 1, this);
}

void SharedFlight::refreshAircraftBindings(Link::Time now) {
  if (!refreshAircraftBindings_ || !local_ || now < nextAircraftBindingAttempt_) return;
  if (simulator_.airframe() != aircraft::kStockB738Airframe) {
    refreshAircraftBindings_ = false;
    return;
  }
  nextAircraftBindingAttempt_ = now + 500ms;
  if (!simulator_.loadB738Profile()) return;
  for (const auto& binding : simulator_.b738()->bindings())
    XPLMRegisterCommandHandler(binding.second, commandHandler, 1, this);
  refreshAircraftBindings_ = false;
}

void SharedFlight::releaseAircraftBindings() {
  if (const auto& profile = simulator_.b738()) {
    for (const auto& binding : profile->bindings())
      XPLMUnregisterCommandHandler(binding.second, commandHandler, 1, this);
    simulator_.unloadB738Profile();
  }
  refreshAircraftBindings_ = true;
  nextAircraftBindingAttempt_ = {};
}

void SharedFlight::refreshLeverEpoch() {
  if (link_.epoch() == b738LeverEpoch_) return;
  b738LeverEpoch_ = link_.epoch();
  b738LeverSync_ = {};
  pendingB738LeverInput_.reset();
  processedB738LeverRequest_ = 0;
}

void SharedFlight::queueLeverInput(const protocol::B738LeverInput& input) {
  const auto latest = pendingB738LeverInput_ ? pendingB738LeverInput_->request : processedB738LeverRequest_;
  if (!session::B738LeverSync::newerRequest(input.request, latest)) return;
  if (!pendingB738LeverInput_) {
    pendingB738LeverInput_ = input;
    return;
  }
  auto& pending = *pendingB738LeverInput_;
  for (std::size_t index = 0; index < protocol::kB738LeverCount; ++index) {
    if (input.changed & (1u << index)) pending.positions.values[index] = input.positions.values[index];
  }
  pending.changed |= input.changed;
  pending.request = input.request;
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
      if (link_.phase() != Phase::Independent || match_) break;
      if (!readyToJoin() || simulator_.airframe().empty()) {
        notice_ = "Park a stock aircraft near your peer first.";
        break;
      }
      if (++nextId_ == 0) ++nextId_;
      send(link_.invite(nextId_, simulator_.airframe(), now));
      break;
    case CockpitAction::Accept:
      acceptInvite(now);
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

void SharedFlight::acceptInvite(Link::Time now) {
  if (link_.phase() != Phase::InviteReceived || match_) return;
  if (!readyToJoin() || !simulator_.canMirror()) {
    notice_ = "Park near your peer before accepting.";
    return;
  }
  auto original = simulator_.airframe();
  if (original == link_.airframe()) {
    send(link_.answer(true, now));
    return;
  }
  if (local_->engineBits != 0) {
    notice_ = "Shut down your engines before loading the invited aircraft.";
    return;
  }
  auto originalConfig = simulator_.groundFlightConfig(original, *local_);
  auto targetConfig = simulator_.groundFlightConfig(link_.airframe(), *local_);
  if (!originalConfig || !targetConfig) {
    notice_ = "The matching stock aircraft is unavailable. Load the exact variant manually.";
    return;
  }
  auto loading = link_.loadAircraft(now);
  if (!loading) return;
  match_ = AircraftMatch{std::move(original), link_.airframe(), std::move(*originalConfig), std::move(*targetConfig),
                         simulator_.saveFlight(*local_)};
  send(std::move(loading));
}

void SharedFlight::beforePhysics() {
  if (!match_) return;
  const bool returning = match_->stage == MatchStage::ReturnQueued;
  if (!returning && match_->stage != MatchStage::Queued) return;
  const auto airframe = simulator_.airframe();
  if (returning && airframe != match_->target) {
    match_.reset();
    return;
  }
  if (!returning && (airframe != match_->original || !readyToJoin() || local_->engineBits != 0)) {
    send(link_.leave());
    match_.reset();
    notice_ = "Aircraft matching stopped because your flight changed.";
    return;
  }
  match_->stage = returning ? MatchStage::Returning : MatchStage::Loading;
  match_->deadline = Clock::now() + 75s;
  match_->loadObserved = false;
  // The SDK can send a player-aircraft load message during the initialization call.
  const auto config = returning ? match_->originalConfig : match_->targetConfig;
  if (simulator_.startGroundFlight(config)) return;
  match_.reset();
  if (!returning) send(link_.leave());
  notice_ = returning ? "X-Plane could not reload your original aircraft." : "X-Plane could not load the invited aircraft.";
}

void SharedFlight::aircraftLoaded() {
  if (match_ && (match_->stage == MatchStage::Loading || match_->stage == MatchStage::Returning)) {
    match_->loadObserved = true;
  } else {
    reset(false);
  }
  releaseAircraftBindings();
}

void SharedFlight::aircraftUnloaded() {
  if (match_ && (match_->stage == MatchStage::Loading || match_->stage == MatchStage::Returning)) {
    simulator_.restore(false);
  } else {
    reset(false);
  }
  releaseAircraftBindings();
}

void SharedFlight::updateMatch(Link::Time now) {
  if (!match_ || (match_->stage != MatchStage::Loading && match_->stage != MatchStage::Returning)) return;
  const auto airframe = simulator_.airframe();
  const bool returning = match_->stage == MatchStage::Returning;
  const auto& wanted = returning ? match_->original : match_->target;
  if (match_->loadObserved && local_ && parked(*local_) && airframe == wanted) {
    if (returning) {
      if (match_->saved.b738Panel && !simulator_.b738() && now < match_->deadline) return;
      simulator_.restoreSettings(match_->saved);
      match_.reset();
      notice_ = "Original parked aircraft restored.";
    } else if (match_->returnAfterLoad || link_.phase() != Phase::GuestLoading) {
      match_->stage = MatchStage::ReturnQueued;
    } else if (readyToJoin() && simulator_.canMirror()) {
      match_->stage = MatchStage::Matched;
      send(link_.answer(true, now));
      if (link_.phase() == Phase::Independent) recover();
    } else if (now >= match_->deadline) {
      send(link_.leave());
      recover();
      notice_ = "Your peer is no longer parked nearby. Restoring your original aircraft.";
    }
    return;
  }
  if (now < match_->deadline) return;
  if (!returning) send(link_.leave());
  if (match_ && !returning && airframe == match_->target) match_->stage = MatchStage::ReturnQueued;
  else match_.reset();
  notice_ = "The aircraft load did not finish.";
}

void SharedFlight::handle(network::TimedCockpitPacket message, Link::Time now) {
  const auto& packet = message.packet;
  if (packet.kind == Kind::SessionControl) {
    const auto signal = protocol::decodeCockpitSignal(packet);
    if (!signal) return;
    if (signal->verb == Link::Verb::Invite && link_.phase() == Phase::Independent && match_) {
      send(protocol::CockpitSignal{Link::Verb::Leave, signal->cockpit, signal->epoch, {}});
      return;
    }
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
  } else if (packet.kind == Kind::B738PanelSnapshot && link_.phase() == Phase::Guest &&
             now - message.receivedAt <= 500ms) {
    if (auto panel = protocol::decodeB738Panel(body)) simulator_.mirrorB738Panel(*panel);
  } else if (packet.kind == Kind::B738LeverSnapshot && link_.phase() == Phase::Guest &&
             simulator_.b738() && now - message.receivedAt <= 500ms) {
    refreshLeverEpoch();
    if (const auto levers = protocol::decodeB738LeverState(body)) b738LeverSync_.receive(*levers);
  } else if (packet.kind == Kind::B738LeverRequest && link_.phase() == Phase::Host &&
             simulator_.b738() && now - message.receivedAt <= 500ms) {
    refreshLeverEpoch();
    if (const auto input = protocol::decodeB738LeverInput(body)) queueLeverInput(*input);
  } else if (packet.kind == Kind::FlightControls && now - message.receivedAt <= 250ms &&
             link_.acceptsRemoteControls(id, packet.ownershipEpoch)) {
    if (auto controls = protocol::decodeFlightControls(body)) {
      if (!controls_) firstInput_ = now;
      controls_ = std::move(controls);
      link_.remoteControlsReceived(now);
    }
  } else if (packet.kind == Kind::CockpitCommand && link_.phase() == Phase::Host &&
             now + 450ms >= nextCommand_) {
    // A short burst can contain an entire keypad entry even when packets arrive in one frame.
    if (const auto command = protocol::decodeCockpitCommand(body); command && simulator_.applyCommand(*command))
      nextCommand_ = std::max(now, nextCommand_) + 50ms;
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
  local_ = local;
  remote_ = std::move(remote);
  refreshAircraftBindings(now);
  updateMatch(now);
  if (!connected_) return;
  refreshLeverEpoch();
  if (const auto& profile = simulator_.b738(); profile && link_.phase() == Phase::Guest && b738LeverSync_.state()) {
    if (const auto positions = profile->levers()) b738LeverSync_.observe(*positions, profile->mouseDragActive(), now);
  }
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
  refreshLeverEpoch();

  if (const auto& profile = simulator_.b738(); profile && link_.phase() == Phase::Host && pendingB738LeverInput_) {
    profile->applyLeverInput(*pendingB738LeverInput_, !local_ || local_->onGround);
    processedB738LeverRequest_ = pendingB738LeverInput_->request;
    pendingB738LeverInput_.reset();
  }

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
    if (const auto& profile = simulator_.b738()) {
      if (const auto panel = profile->capture()) {
        const auto panelPayload = protocol::encodeB738Panel(*panel);
        transport_.sendCockpit(protocol::cockpitPacket(Kind::B738PanelSnapshot, link_.id(), link_.epoch(), panelPayload),
                               generation_);
      }
      if (const auto positions = profile->levers()) {
        const auto levers = protocol::encodeB738LeverState({*positions, processedB738LeverRequest_});
        transport_.sendCockpit(protocol::cockpitPacket(Kind::B738LeverSnapshot, link_.id(), link_.epoch(), levers),
                               generation_);
      }
    }
  }

  if (const auto& profile = simulator_.b738(); profile && link_.phase() == Phase::Guest && b738LeverSync_.state()) {
    if (const auto input = b738LeverSync_.nextInput(now)) {
      const auto payload = protocol::encodeB738LeverInput(*input);
      if (transport_.sendCockpit(protocol::cockpitPacket(Kind::B738LeverRequest, link_.id(), link_.epoch(), payload),
                                 generation_)) {
        b738LeverSync_.sent(*input, now);
      }
    }
    const auto mask = b738LeverSync_.mirrorMask(now);
    simulator_.mirrorB738Levers(b738LeverSync_.state()->positions, mask);
    if (const auto positions = profile->levers()) b738LeverSync_.mirrored(*positions, mask);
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
  if (const auto& profile = self.simulator_.b738(); profile && profile->applying()) return 1;
  if (phase == xplm_CommandBegin) {
    if (const auto id = self.simulator_.guestCommand(command)) {
      const std::array body{static_cast<std::byte>(*id)};
      self.transport_.sendCockpit(protocol::cockpitPacket(Kind::CockpitCommand, self.link_.id(),
                                                         self.link_.epoch(), body), self.generation_);
    }
  }
  return 0;
}

void SharedFlight::recover(bool restorePose) {
  simulator_.restore(restorePose && !match_);
  if (match_) {
    if (!restorePose || match_->stage == MatchStage::Queued) match_.reset();
    else if (match_->stage == MatchStage::Loading) match_->returnAfterLoad = true;
    else if (match_->stage == MatchStage::Matched) match_->stage = MatchStage::ReturnQueued;
  }
  snapshot_.reset();
  controls_.reset();
  b738LeverSync_ = {};
  pendingB738LeverInput_.reset();
  b738LeverEpoch_ = 0;
  processedB738LeverRequest_ = 0;
  nextCommand_ = {};
  pose_ = sync::AircraftInterpolator{65ms};
}

void SharedFlight::reset(bool restorePose) {
  if (connected_) {
    if (auto message = link_.leave()) transport_.sendCockpit(protocol::encodeCockpitSignal(*message), generation_);
  }
  link_.reset();
  recover(restorePose);
  local_.reset();
  remote_.reset();
  notice_.clear();
}

bool SharedFlight::hidePeer() const { return link_.active() || simulator_.mirroring(); }
bool SharedFlight::mirrorsPeer() const { return simulator_.mirroring(); }

std::array<bool, 6> SharedFlight::available() const {
  using P = Phase;
  const auto phase = link_.phase();
  return {connected_ && phase == P::Independent && !match_, phase == P::InviteReceived && !match_, phase != P::Independent,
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

const char* SharedFlight::acceptLabel() const {
  if (link_.phase() == Phase::InviteReceived && simulator_.airframe() != link_.airframe()) return "Load variant and join";
  return "Accept cockpit invite";
}

std::string SharedFlight::status() const {
  if (match_ && (match_->stage == MatchStage::ReturnQueued || match_->stage == MatchStage::Returning))
    return "Shared cockpit: restoring your original aircraft";
  switch (link_.phase()) {
    case Phase::Independent: return "Shared cockpit: Separate Aircraft";
    case Phase::InviteSent: return "Shared cockpit: invitation sent";
    case Phase::InviteReceived: return "Shared cockpit invite: " + link_.airframe().substr(link_.airframe().rfind('/') + 1);
    case Phase::GuestLoading: return "Shared cockpit: loading the invited aircraft";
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
