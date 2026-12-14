#include "shared_cockpit/SharedFlight.hpp"

#include "aircraft_profiles/AircraftProfile.hpp"
#include "protocol/StateCodec.hpp"

#include <algorithm>
#include <random>
#include <utility>

namespace xpt::shared_cockpit {
namespace {
using namespace std::chrono_literals;
using Link = session::CockpitLink;
using Phase = session::CockpitPhase;
using Kind = protocol::MessageKind;
using Clock = std::chrono::steady_clock;
using session::EntryMode;

bool hasExpandedProfile(std::string_view airframe) {
  return airframe == aircraft::kStockC172SpAirframe || airframe == aircraft::kStockB738Airframe ||
         airframe == aircraft::kStockSf50Airframe;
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
  const auto model = simulator_.airframe();
  nextAircraftBindingAttempt_ = now + 500ms;
  if (hasExpandedProfile(model) && !simulator_.expanded() && simulator_.loadExpandedProfile()) {
    for (const auto command : simulator_.expanded()->bindings())
      XPLMRegisterCommandHandler(command, panelCommandHandler, 1, this);
  }
  if (model == aircraft::kStockB738Airframe && !simulator_.b738()) {
    if (!simulator_.loadB738Profile()) return;
    for (const auto& binding : simulator_.b738()->bindings())
      XPLMRegisterCommandHandler(binding.second, commandHandler, 1, this);
    for (const auto& binding : simulator_.b738()->avionics().bindings())
      XPLMRegisterCommandHandler(binding.first, b738CommandHandler, 1, this);
  } else if (model == aircraft::kStockSf50Airframe && !simulator_.sf50()) {
    if (!simulator_.loadSf50Profile()) return;
    for (const auto& binding : simulator_.sf50()->bindings())
      XPLMRegisterCommandHandler(binding.first, sf50CommandHandler, 1, this);
  }
  refreshAircraftBindings_ = hasExpandedProfile(model) && !simulator_.expanded();
}

void SharedFlight::releaseAircraftBindings() {
  if (auto& profile = simulator_.expanded()) {
    profile->resetInputs();
    for (const auto command : profile->bindings())
      XPLMUnregisterCommandHandler(command, panelCommandHandler, 1, this);
    simulator_.unloadExpandedProfile();
  }
  if (auto& profile = simulator_.b738()) {
    profile->avionics().releaseApu();
    for (const auto& binding : profile->avionics().bindings())
      XPLMUnregisterCommandHandler(binding.first, b738CommandHandler, 1, this);
    for (const auto& binding : profile->bindings())
      XPLMUnregisterCommandHandler(binding.second, commandHandler, 1, this);
    simulator_.unloadB738Profile();
  }
  if (const auto& profile = simulator_.sf50()) {
    for (const auto& binding : profile->bindings())
      XPLMUnregisterCommandHandler(binding.first, sf50CommandHandler, 1, this);
    simulator_.unloadSf50Profile();
  }
  refreshAircraftBindings_ = true;
  nextAircraftBindingAttempt_ = {};
}

void SharedFlight::refreshInputEpoch() {
  if (link_.epoch() == inputEpoch_) return;
  inputEpoch_ = link_.epoch();
  b738LeverSync_ = {};
  pendingB738LeverInput_.reset();
  processedB738LeverRequest_ = 0;
  if (auto& profile = simulator_.b738()) profile->avionics().releaseApu();
  b738LastFuel_.reset();
  b738FuelRequests_ = {};
  b738MouseWasDown_ = false;
  sf50GuestGear_.reset();
  sf50LastGear_.reset();
  sf50MouseWasDown_ = false;
  if (auto& profile = simulator_.expanded()) profile->resetInputs();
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

bool SharedFlight::sendB738Input(const protocol::B738SystemsInput& input) {
  if (link_.phase() != Phase::Guest || !b738Fmc_.mcpLights) return false;
  const auto payload = protocol::encodeB738SystemsInput(input);
  return transport_.sendCockpit(protocol::cockpitPacket(Kind::B738SystemsInput, link_.id(), link_.epoch(), payload),
                                generation_);
}

void SharedFlight::b738CduKey(std::size_t unit, std::size_t key) {
  const auto& profile = simulator_.b738();
  if (!profile || unit >= b738Fmc_.screens.size() || !b738Fmc_.screens[unit] || !profile->avionics().cduKey(unit, key))
    return;
  sendB738Input({protocol::B738InputKind::CduKey, static_cast<std::uint8_t>(key), static_cast<std::uint8_t>(unit)});
}

void SharedFlight::observeB738Fuel(Link::Time now) {
  const auto& profile = simulator_.b738();
  if (!profile || link_.phase() != Phase::Guest || !b738Fmc_.mcpLights) return;
  const auto pumps = profile->avionics().fuelPumps();
  const bool mouseDown = profile->mouseDragActive();
  for (std::size_t i = 0; i < pumps.size(); ++i) {
    auto& request = b738FuelRequests_[i];
    if (request && now >= request->expires) request.reset();
    // Stock fuel-pump manipulators write the array directly. Only treat a local cockpit click as input.
    if (b738LastFuel_ && (mouseDown || b738MouseWasDown_) && pumps[i] <= 1 && pumps[i] != (*b738LastFuel_)[i])
      request = FuelRequest{pumps[i], now + 750ms, false};
    if (request && !request->sent)
      request->sent = sendB738Input({protocol::B738InputKind::FuelPump, static_cast<std::uint8_t>(i), request->value});
  }
  b738MouseWasDown_ = mouseDown;
  b738LastFuel_ = pumps;
}

void SharedFlight::receiveB738Overhead(const protocol::B738OverheadSnapshot& overhead, Link::Time now) {
  const auto& profile = simulator_.b738();
  if (!profile) return;
  std::uint8_t pending{};
  for (std::size_t i = 0; i < b738FuelRequests_.size(); ++i) {
    auto& request = b738FuelRequests_[i];
    if (!request) continue;
    const auto target = overhead.switches[static_cast<std::size_t>(protocol::B738Switch::FuelPumpLeft) + i];
    if (now >= request->expires || (request->sent && target == request->value)) request.reset();
    else pending |= static_cast<std::uint8_t>(1u << i);
  }
  simulator_.mirrorB738Overhead(overhead, pending);
  b738LastFuel_ = profile->avionics().fuelPumps();
  b738Fmc_.mcpLights = overhead.mcpLights;
}

bool SharedFlight::sendSf50Input(protocol::Sf50Input input) {
  if (link_.phase() != Phase::Guest || !sf50Systems_) return false;
  const auto body = protocol::encodeSf50Input(input);
  return transport_.sendCockpit(protocol::cockpitPacket(Kind::Sf50Input, link_.id(), link_.epoch(), body), generation_);
}

void SharedFlight::observeSf50Gear(Link::Time now) {
  const auto& profile = simulator_.sf50();
  if (!profile || link_.phase() != Phase::Guest || !sf50Systems_) return;
  const auto lever = profile->gearLeverDown();
  const bool mouse = profile->mouseInCockpit();
  if (lever) {
    if (sf50LastGear_ && lever != sf50LastGear_ && (mouse || sf50MouseWasDown_)) {
      const auto button = *lever ? protocol::Sf50Panel::GearDown : protocol::Sf50Panel::GearUp;
      if (sendSf50Input({0, static_cast<std::uint8_t>(button)})) sf50GuestGear_ = GearRequest{*lever, now + 750ms};
    }
    sf50LastGear_ = lever;
  }
  sf50MouseWasDown_ = mouse;
}

void SharedFlight::receiveSf50Systems(protocol::Sf50Systems systems, Link::Time now) {
  const auto& profile = simulator_.sf50();
  if (!profile) return;
  if (sf50GuestGear_) {
    const auto actual = systems.positions[static_cast<std::size_t>(protocol::Sf50Switch::GearDown)];
    if (actual == static_cast<std::uint8_t>(sf50GuestGear_->down) || now >= sf50GuestGear_->expires)
      sf50GuestGear_.reset();
  }
  simulator_.mirrorSf50(systems, sf50GuestGear_.has_value() || sf50MouseWasDown_);
  if (const auto lever = profile->gearLeverDown()) sf50LastGear_ = lever;
  sf50Systems_ = std::move(systems);
}

std::vector<std::string> SharedFlight::panelReadback() const {
  const auto& profile = simulator_.expanded();
  return profile && sharedPanel_ ? profile->readback(*sharedPanel_) : std::vector<std::string>{};
}

bool SharedFlight::sendPanelInput(protocol::PanelInput input) {
  if (link_.phase() != Phase::Guest || !sharedPanel_) return false;
  const auto body = protocol::encodePanelInput(input);
  return transport_.sendCockpit(protocol::cockpitPacket(Kind::PanelInput, link_.id(), link_.epoch(), body), generation_);
}

bool SharedFlight::readyToJoin() const {
  return availableEntry() == link_.entryMode();
}

std::optional<EntryMode> SharedFlight::availableEntry() const {
  if (!local_ || !remote_) return std::nullopt;
  if (session::canJoinFlight(EntryMode::Parked, *local_, *remote_)) return EntryMode::Parked;
  if (hasExpandedProfile(simulator_.airframe()) && simulator_.airborneClearance() &&
      session::canJoinFlight(EntryMode::Airborne, *local_, *remote_)) return EntryMode::Airborne;
  return std::nullopt;
}

bool SharedFlight::send(std::optional<protocol::CockpitSignal> signal) {
  if (signal && !transport_.sendCockpit(protocol::encodeCockpitSignal(*signal), generation_)) {
    link_.reset();
    recover();
    notice_ = "Cockpit session queue was unavailable.";
    return false;
  }
  return true;
}

void SharedFlight::invite(Link::Time now) {
  const auto phase = link_.phase();
  if ((phase != Phase::Independent && phase != Phase::JoinRequested) || match_) return;
  const auto entry = availableEntry();
  const auto model = simulator_.airframe();
  if (!entry || model.empty()) {
    notice_ = "Park nearby or fly the same supported stock aircraft nearby in stable flight.";
    return;
  }
  if (++nextId_ == 0) ++nextId_;
  send(link_.invite(phase == Phase::JoinRequested ? link_.id() : nextId_, model, now, *entry));
}

void SharedFlight::action(CockpitAction action) {
  if (!connected_) return;
  const auto now = Clock::now();
  notice_.clear();
  switch (action) {
    case CockpitAction::Invite:
      invite(now);
      break;
    case CockpitAction::Accept:
      if (link_.phase() == Phase::JoinRequested) invite(now);
      else acceptInvite(now);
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
    case CockpitAction::RequestJoin:
      if (link_.phase() != Phase::Independent || match_) break;
      if (++nextId_ == 0) ++nextId_;
      send(link_.requestJoin(nextId_, now));
      break;
    case CockpitAction::LeaveFormation:
      if (link_.phase() == Phase::Independent && !match_ && !airportDeparture_)
        formationRequested_ = true;
      else
        leaveFormation(now);
      break;
    case CockpitAction::LeaveAirport:
      leaveAirport();
      break;
  }
}

void SharedFlight::leaveFormation(Link::Time now) {
  if (link_.phase() != Phase::Guest || !snapshot_ || !local_ || local_->engineBits == 0 ||
      now - lastSnapshot_ > 500ms) {
    notice_ = "Formation exit requires fresh aircraft state and your engines running.";
    return;
  }
  const auto departure = session::formationDeparture(snapshot_->pose);
  if (!departure || !simulator_.terrainClear(*departure)) {
    notice_ = "Formation exit requires steady flight above 1,000 feet AGL.";
    return;
  }
  if (!send(link_.leave())) return;
  match_.reset();
  recover(true, &*departure);
  notice_ = "Separate aircraft. You are behind and to the right of your peer.";
}

void SharedFlight::leaveAirport() {
  if (link_.phase() != Phase::Guest || !local_) return;
  auto airport = simulator_.nearestAirport(*local_);
  if (!airport) {
    notice_ = "X-Plane could not find a nearby airport.";
    return;
  }
  if (!send(link_.leave())) return;
  match_.reset();
  recover();
  airportDeparture_ = std::move(airport);
}

void SharedFlight::acceptInvite(Link::Time now) {
  if (link_.phase() != Phase::InviteReceived || match_) return;
  auto original = simulator_.airframe();
  if (link_.entryMode() == EntryMode::Airborne && original != link_.airframe()) {
    notice_ = "Airborne joins require the exact same stock aircraft.";
    return;
  }
  if (!readyToJoin() || !simulator_.canMirror()) {
    notice_ = link_.entryMode() == EntryMode::Airborne
                  ? "Fly nearby in stable flight above 1,000 feet AGL before accepting."
                  : "Park near your peer before accepting.";
    return;
  }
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
  if (auto airport = std::exchange(airportDeparture_, std::nullopt)) {
    simulator_.startAtAirport(*airport);
    notice_ = "Separate aircraft at " + *airport + ".";
    return;
  }
  if (std::exchange(formationRequested_, false)) {
    const auto departure = remote_ ? session::formationDeparture(*remote_) : std::nullopt;
    if (!connected_ || link_.phase() != Phase::Independent || !local_ || !departure ||
        !session::canRendezvous(*local_, *remote_) || !simulator_.airborneClearance() ||
        !simulator_.terrainClear(*departure)) {
      notice_ = "Formation requires nearby, steady flight above 1,000 feet AGL.";
    } else if (simulator_.placeInFormation(*departure, *local_)) {
      notice_ = "You are behind and to the right of your peer.";
    } else {
      notice_ = "X-Plane could not place your aircraft in formation.";
    }
    return;
  }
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
  if (match_->loadObserved && local_ && session::isParked(*local_) && airframe == wanted) {
    if (returning) {
      const bool profilePending = (match_->saved.b738Panel && !simulator_.b738()) ||
                                  (match_->saved.sf50Systems && !simulator_.sf50()) ||
                                  (match_->saved.panel && !simulator_.expanded());
      if (profilePending && now < match_->deadline) return;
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
    if ((signal->verb == Link::Verb::Invite || signal->verb == Link::Verb::InviteAirborne ||
         signal->verb == Link::Verb::RequestJoin) && link_.phase() == Phase::Independent && (match_ || airportDeparture_)) {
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
    if (!snapshot || !local_ || now - message.receivedAt > 500ms || snapshot->pose.icaoType != local_->icaoType) return;
    if (link_.phase() == Phase::GuestPreparing) {
      if (!session::canJoinFlight(link_.entryMode(), *local_, snapshot->pose)) return;
      if (link_.entryMode() == EntryMode::Airborne &&
          (!simulator_.airborneClearance() || !simulator_.terrainClear(snapshot->pose))) return;
      if (link_.airframe() == aircraft::kStockSf50Airframe && !simulator_.sf50()) return;
      if (simulator_.airframe() != link_.airframe() || !simulator_.beginGuest(*local_)) {
        send(link_.leave());
        recover();
        notice_ = "X-Plane could not reserve the guest aircraft position override.";
        return;
      }
      simulator_.mirror(*snapshot);
      if (!simulator_.poseApplied(snapshot->pose)) {
        send(link_.leave());
        recover();
        notice_ = "X-Plane could not verify the host position. Your flight was restored.";
        return;
      }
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
    refreshInputEpoch();
    if (const auto levers = protocol::decodeB738LeverState(body)) b738LeverSync_.receive(*levers);
  } else if (packet.kind == Kind::B738LeverRequest && link_.phase() == Phase::Host &&
             simulator_.b738() && now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (const auto input = protocol::decodeB738LeverInput(body)) queueLeverInput(*input);
  } else if (packet.kind == Kind::B738OverheadSnapshot && link_.phase() == Phase::Guest &&
             now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (const auto overhead = protocol::decodeB738Overhead(body)) receiveB738Overhead(*overhead, now);
  } else if ((packet.kind == Kind::B738Cdu1Snapshot || packet.kind == Kind::B738Cdu2Snapshot) &&
             link_.phase() == Phase::Guest && simulator_.b738() && now - message.receivedAt <= 500ms) {
    if (auto screen = protocol::decodeB738Cdu(body))
      b738Fmc_.screens[packet.kind == Kind::B738Cdu1Snapshot ? 0 : 1] = std::move(screen);
  } else if (packet.kind == Kind::B738SystemsInput && link_.phase() == Phase::Host && simulator_.b738() &&
             now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (const auto input = protocol::decodeB738SystemsInput(body)) {
      auto& avionics = simulator_.b738()->avionics();
      if (input->kind == protocol::B738InputKind::ReleaseApu) avionics.releaseApu();
      else if (now + 450ms >= nextCommand_ && avionics.applyInput(*input, now))
        nextCommand_ = std::max(now, nextCommand_) + 50ms;
    }
  } else if (packet.kind == Kind::Sf50SystemsSnapshot && link_.phase() == Phase::Guest &&
             now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (auto systems = protocol::decodeSf50Systems(body)) receiveSf50Systems(std::move(*systems), now);
  } else if (packet.kind == Kind::Sf50RouteSnapshot && link_.phase() == Phase::Guest && simulator_.sf50() &&
             now - message.receivedAt <= 1500ms) {
    if (auto route = protocol::decodeCockpitRoute(body)) sharedRoute_ = std::move(route);
  } else if (packet.kind == Kind::SharedRouteSnapshot && link_.phase() == Phase::Guest && simulator_.expanded() &&
             now - message.receivedAt <= 1500ms) {
    if (auto route = protocol::decodeCockpitRoute(body)) sharedRoute_ = std::move(route);
  } else if (packet.kind == Kind::SecondaryRouteSnapshot && link_.phase() == Phase::Guest && simulator_.expanded() &&
             now - message.receivedAt <= 1500ms) {
    if (auto route = protocol::decodeCockpitRoute(body)) secondaryRoute_ = std::move(route);
  } else if ((packet.kind == Kind::NativePlanPrimary || packet.kind == Kind::NativePlanSecondary) &&
             link_.phase() == Phase::Guest && !match_ && peerSupportsNativePlans_ &&
             hasExpandedProfile(link_.airframe()) && now - message.receivedAt <= 1200ms) {
    if (auto plan = protocol::decodeNativeFlightPlan(body)) {
      const std::size_t unit = packet.kind == Kind::NativePlanPrimary ? 0 : 1;
      if (unit == 0 || link_.airframe() != aircraft::kStockSf50Airframe) simulator_.mirrorNativePlan(unit, *plan);
    }
  } else if (packet.kind == Kind::PanelSnapshot && link_.phase() == Phase::Guest && simulator_.expanded() &&
             now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (auto panel = protocol::decodePanelState(body); panel && simulator_.mirrorPanel(*panel, now))
      sharedPanel_ = std::move(panel);
  } else if (packet.kind == Kind::PanelInput && link_.phase() == Phase::Host && simulator_.expanded() &&
             now - message.receivedAt <= 500ms) {
    refreshInputEpoch();
    if (const auto input = protocol::decodePanelInput(body)) {
      auto& panel = *simulator_.expanded();
      if (input->event == protocol::PanelEvent::Release) panel.apply(*input, now);
      else if (now + 450ms >= nextCommand_ && panel.apply(*input, now))
        nextCommand_ = std::max(now, nextCommand_) + 50ms;
    }
  } else if (packet.kind == Kind::Sf50Input && link_.phase() == Phase::Host && simulator_.sf50() &&
             now - message.receivedAt <= 500ms && now + 450ms >= nextCommand_) {
    if (const auto input = protocol::decodeSf50Input(body); input &&
        simulator_.sf50()->apply(*input, !local_ || local_->onGround))
      nextCommand_ = std::max(now, nextCommand_) + 50ms;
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
  peerSupportsNativePlans_ = session.peer && session.peer->nativeFlightPlans;
  local_ = local;
  remote_ = std::move(remote);
  refreshAircraftBindings(now);
  updateMatch(now);
  if (!connected_) return;
  refreshInputEpoch();
  observeB738Fuel(now);
  observeSf50Gear(now);
  if (auto& panel = simulator_.expanded()) {
    panel->tick(now);
    if (link_.phase() == Phase::Guest && sharedPanel_)
      panel->observe(now, [this](protocol::PanelInput input) { return sendPanelInput(input); });
  }
  if (auto& profile = simulator_.b738()) profile->avionics().tick(now);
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
  refreshInputEpoch();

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
    if (const auto& panel = simulator_.expanded()) {
      const auto body = protocol::encodePanelState(panel->capture());
      transport_.sendCockpit(protocol::cockpitPacket(Kind::PanelSnapshot, link_.id(), link_.epoch(), body), generation_);
    }
    if (const auto& profile = simulator_.sf50()) {
      const auto systems = protocol::encodeSf50Systems(profile->systems());
      transport_.sendCockpit(protocol::cockpitPacket(Kind::Sf50SystemsSnapshot, link_.id(), link_.epoch(), systems),
                             generation_);
    }
    if (const auto& profile = simulator_.b738()) {
      const auto overhead = protocol::encodeB738Overhead(profile->avionics().overhead());
      transport_.sendCockpit(protocol::cockpitPacket(Kind::B738OverheadSnapshot, link_.id(), link_.epoch(), overhead),
                             generation_);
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
  if (const auto& profile = simulator_.b738(); profile && link_.phase() == Phase::Host && now >= nextCdu_) {
    nextCdu_ = now + 150ms;
    for (std::size_t unit = 0; unit < 2; ++unit) {
      if (const auto screen = profile->avionics().cdu(unit)) {
        const auto payload = protocol::encodeB738Cdu(*screen);
        const auto kind = unit == 0 ? Kind::B738Cdu1Snapshot : Kind::B738Cdu2Snapshot;
        transport_.sendCockpit(protocol::cockpitPacket(kind, link_.id(), link_.epoch(), payload), generation_);
      }
    }
  }
  if ((simulator_.sf50() || simulator_.expanded()) && link_.phase() == Phase::Host && now >= nextSharedRoute_) {
    nextSharedRoute_ = now + 500ms;
    const auto kind = simulator_.sf50() ? Kind::Sf50RouteSnapshot : Kind::SharedRouteSnapshot;
    const auto publishRoute = [this](Kind routeKind, bool secondary) {
      if (const auto route = simulator_.captureRoute(secondary)) {
        const auto body = protocol::encodeCockpitRoute(*route);
        if (!body.empty())
          transport_.sendCockpit(protocol::cockpitPacket(routeKind, link_.id(), link_.epoch(), body), generation_);
      }
    };
    publishRoute(kind, false);
    if (!simulator_.sf50()) publishRoute(Kind::SecondaryRouteSnapshot, true);
  }
  if (peerSupportsNativePlans_ && link_.phase() == Phase::Host && hasExpandedProfile(link_.airframe()) &&
      now >= nextNativePlan_) {
    nextNativePlan_ = now + 3s;
    const auto publishPlan = [this](std::size_t unit, Kind kind) {
      if (const auto route = simulator_.navigation().capture(unit)) {
        const auto body = protocol::encodeNativeFlightPlan(*route);
        if (!body.empty())
          transport_.sendCockpit(protocol::cockpitPacket(kind, link_.id(), link_.epoch(), body), generation_);
      }
    };
    publishPlan(0, Kind::NativePlanPrimary);
    if (link_.airframe() != aircraft::kStockSf50Airframe) publishPlan(1, Kind::NativePlanSecondary);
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
    constexpr auto period = 16667us;
    nextControls_ = std::max(nextControls_, now - period) + period;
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

int SharedFlight::b738CommandHandler(XPLMCommandRef command, XPLMCommandPhase phase, void* refcon) {
  auto& self = *static_cast<SharedFlight*>(refcon);
  if (self.link_.phase() != Phase::Guest || !self.b738Fmc_.mcpLights) return 1;
  const auto& profile = self.simulator_.b738();
  if (!profile || profile->avionics().mirroring()) return 1;
  const auto& bindings = profile->avionics().bindings();
  const auto binding = std::find_if(bindings.begin(), bindings.end(), [command](const auto& entry) {
    return entry.first == command;
  });
  if (binding == bindings.end()) return 1;
  const auto& input = binding->second;
  if (phase == xplm_CommandBegin) self.sendB738Input(input);
  else if (phase == xplm_CommandEnd && input.kind == protocol::B738InputKind::Button &&
           input.index == static_cast<std::uint8_t>(protocol::B738Button::ApuDown))
    self.sendB738Input({protocol::B738InputKind::ReleaseApu, 0, 0});
  return 0;
}

int SharedFlight::sf50CommandHandler(XPLMCommandRef command, XPLMCommandPhase phase, void* refcon) {
  auto& self = *static_cast<SharedFlight*>(refcon);
  const auto& profile = self.simulator_.sf50();
  if (self.link_.phase() != Phase::Guest || !self.sf50Systems_ || !profile || profile->applying()) return 1;
  if (phase == xplm_CommandBegin) {
    const auto& bindings = profile->bindings();
    const auto binding = std::find_if(bindings.begin(), bindings.end(), [command](const auto& entry) {
      return entry.first == command;
    });
    if (binding != bindings.end()) self.sendSf50Input(binding->second);
  }
  return 0;
}

int SharedFlight::panelCommandHandler(XPLMCommandRef command, XPLMCommandPhase phase, void* refcon) {
  auto& self = *static_cast<SharedFlight*>(refcon);
  const auto& profile = self.simulator_.expanded();
  if (self.link_.phase() != Phase::Guest || !self.sharedPanel_ || !profile) return 1;
  if (const auto input = profile->event(command, phase)) self.sendPanelInput(*input);
  return profile->localFeedback(command) ? 1 : 0;
}

void SharedFlight::recover(bool restorePose, const protocol::AircraftState* departure) {
  simulator_.restore(restorePose && !match_, departure);
  if (match_) {
    if (!restorePose || match_->stage == MatchStage::Queued) match_.reset();
    else if (match_->stage == MatchStage::Loading) match_->returnAfterLoad = true;
    else if (match_->stage == MatchStage::Matched) match_->stage = MatchStage::ReturnQueued;
  }
  snapshot_.reset();
  controls_.reset();
  b738LeverSync_ = {};
  pendingB738LeverInput_.reset();
  inputEpoch_ = 0;
  processedB738LeverRequest_ = 0;
  b738LastFuel_.reset();
  b738FuelRequests_ = {};
  b738MouseWasDown_ = false;
  b738Fmc_ = {};
  nextCdu_ = {};
  sf50GuestGear_.reset();
  sf50LastGear_.reset();
  sf50MouseWasDown_ = false;
  sf50Systems_.reset();
  sharedRoute_.reset();
  secondaryRoute_.reset();
  sharedPanel_.reset();
  nextSharedRoute_ = {};
  nextNativePlan_ = {};
  nextCommand_ = {};
  pose_ = sync::AircraftInterpolator{65ms};
}

void SharedFlight::reset(bool restorePose) {
  if (connected_) {
    if (auto message = link_.leave()) transport_.sendCockpit(protocol::encodeCockpitSignal(*message), generation_);
  }
  link_.reset();
  airportDeparture_.reset();
  formationRequested_ = false;
  recover(restorePose);
  local_.reset();
  remote_.reset();
  notice_.clear();
}

bool SharedFlight::hidePeer() const { return link_.active() || simulator_.mirroring(); }
bool SharedFlight::mirrorsPeer() const { return simulator_.mirroring(); }

std::array<bool, 9> SharedFlight::available() const {
  using P = Phase;
  const auto phase = link_.phase();
  const bool canInvite = connected_ && phase == P::Independent && !match_ && !airportDeparture_;
  return {canInvite, (phase == P::InviteReceived || phase == P::JoinRequested) && !match_, phase != P::Independent,
          (phase == P::Host && !link_.guestFlying() && !link_.transferPending()) ||
              (phase == P::Guest && (link_.guestFlying() || link_.transferPending() || !link_.controlsRequested())),
          phase == P::Host, phase == P::Guest && link_.transferPending(), canInvite,
          (phase == P::Guest && snapshot_ && !snapshot_->pose.onGround) ||
              (canInvite && local_ && remote_ && session::canRendezvous(*local_, *remote_)),
          phase == P::Guest && local_.has_value()};
}

const char* SharedFlight::transferLabel() const {
  if (link_.phase() == Phase::Host) return "Offer controls";
  if (link_.guestFlying()) return "Return controls";
  if (link_.transferPending()) return "Accept controls";
  return "Request controls";
}

const char* SharedFlight::acceptLabel() const {
  if (link_.phase() == Phase::JoinRequested) return "Invite requester";
  if (link_.phase() == Phase::InviteReceived && link_.entryMode() == EntryMode::Airborne) return "Accept airborne invite";
  if (link_.phase() == Phase::InviteReceived && simulator_.airframe() != link_.airframe()) return "Load variant and join";
  return "Accept cockpit invite";
}

const char* SharedFlight::formationLabel() const {
  return link_.phase() == Phase::Guest ? "Leave into formation" : "Spawn near peer";
}

std::string SharedFlight::status() const {
  if (match_ && (match_->stage == MatchStage::ReturnQueued || match_->stage == MatchStage::Returning))
    return "Shared cockpit: restoring your original aircraft";
  switch (link_.phase()) {
    case Phase::Independent: return "Shared cockpit: Separate Aircraft";
    case Phase::JoinRequestSent: return "Shared cockpit: waiting for peer invitation";
    case Phase::JoinRequested: return "Your peer asks to join your cockpit";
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
