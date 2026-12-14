#include "shared_cockpit/NavigationMirror.hpp"

#include <XPLMNavigation.h>
#include <XPLMUtilities.h>

#include <algorithm>
#include <cmath>

namespace xpt::shared_cockpit {
namespace {
// These navigation APIs are optional at runtime. Device indices 0 and 1 are the two primary plans.
template<class Function>
Function symbol(const char* name) {
  return reinterpret_cast<Function>(XPLMFindSymbol(name));
}
}

NavigationMirror::NavigationMirror()
    : save_(symbol<Save>("XPLMSaveFMSFlightPlan")), load_(symbol<Load>("XPLMLoadFMSFlightPlan")),
      countPlan_(symbol<Query>("XPLMCountFMSFlightPlanEntries")),
      getDestination_(symbol<Query>("XPLMGetDestinationFMSFlightPlanEntry")),
      setDestination_(symbol<SetIndex>("XPLMSetDestinationFMSFlightPlanEntry")),
      clear_(symbol<SetIndex>("XPLMClearFMSFlightPlanEntry")),
      entry_(symbol<decltype(entry_)>("XPLMGetFMSFlightPlanEntryInfo")) {}

bool NavigationMirror::available(std::size_t unit) const {
  return unit < devices_.size() && save_ && load_ &&
         (unit == 0 || (countPlan_ && getDestination_ && setDestination_ && clear_ && entry_));
}

int NavigationMirror::count(std::size_t unit) const {
  return unit == 0 ? XPLMCountFMSEntries() : countPlan_(static_cast<int>(unit));
}

int NavigationMirror::destination(std::size_t unit) const {
  return unit == 0 ? XPLMGetDestinationFMSEntry() : getDestination_(static_cast<int>(unit));
}

std::optional<protocol::NativeFlightPlan> NavigationMirror::capture(std::size_t unit) const {
  if (!available(unit)) return std::nullopt;
  protocol::NativeFlightPlan plan;
  const auto entries = count(unit);
  if (entries == 0) return plan;
  if (entries < 0 || entries > 100) return std::nullopt;
  std::array<char, protocol::kMaxFlightPlanBytes + 1> buffer{};
  const auto size = save_(static_cast<int>(unit), buffer.data(), static_cast<unsigned int>(buffer.size()));
  if (size <= 1 || size > buffer.size() || buffer[size - 1] != '\0') return std::nullopt;
  plan.document.assign(buffer.data(), size - 1);

  const int active = destination(unit);
  if (active >= 0 && active < entries) {
    plan.destination = static_cast<std::uint8_t>(active);
    char ident[256]{};
    if (unit == 0)
      XPLMGetFMSEntryInfo(active, nullptr, ident, nullptr, nullptr, &plan.destinationLatitude, &plan.destinationLongitude);
    else
      entry_(static_cast<int>(unit), active, nullptr, ident, nullptr, nullptr,
             &plan.destinationLatitude, &plan.destinationLongitude);
    const auto last = std::find(ident, ident + protocol::kFlightPlanIdentLength, '\0');
    plan.destinationIdent.assign(ident, last);
  }
  return plan;
}

void NavigationMirror::select(std::size_t unit, int index) {
  if (unit == 0) XPLMSetDestinationFMSEntry(index);
  else setDestination_(static_cast<int>(unit), index);
}

void NavigationMirror::setDocument(std::size_t unit, const std::string& document) {
  if (!document.empty()) {
    load_(static_cast<int>(unit), document.c_str(), static_cast<unsigned int>(document.size() + 1));
  } else {
    for (int i = std::clamp(count(unit), 0, 100) - 1; i >= 0; --i) {
      if (unit == 0) XPLMClearFMSEntry(i);
      else clear_(static_cast<int>(unit), i);
    }
  }
}

bool NavigationMirror::matchesDestination(std::size_t unit, const protocol::NativeFlightPlan& plan) const {
  if (plan.destination == protocol::kFlightPlanNoDestination || plan.destination >= count(unit)) return false;
  char ident[256]{};
  float latitude{}, longitude{};
  if (unit == 0) XPLMGetFMSEntryInfo(plan.destination, nullptr, ident, nullptr, nullptr, &latitude, &longitude);
  else entry_(static_cast<int>(unit), plan.destination, nullptr, ident, nullptr, nullptr, &latitude, &longitude);
  const auto last = std::find(ident, ident + protocol::kFlightPlanIdentLength, '\0');
  return plan.destinationIdent == std::string_view(ident, static_cast<std::size_t>(last - ident)) &&
         std::abs(latitude - plan.destinationLatitude) <= 0.02F &&
         std::abs(std::remainder(longitude - plan.destinationLongitude, 360.0F)) <= 0.02F;
}

void NavigationMirror::apply(std::size_t unit, const protocol::NativeFlightPlan& plan) {
  if (!available(unit)) return;
  auto& device = devices_[unit];
  if (!device.saved) {
    device.saved = capture(unit);
    if (!device.saved) return;
  }
  if (device.appliedDocument != plan.document) {
    setDocument(unit, plan.document);
    device.appliedDocument = plan.document;
    device.appliedDestination.reset();
  }
  if (device.appliedDestination != plan.destination && matchesDestination(unit, plan)) {
    select(unit, plan.destination);
    device.appliedDestination = plan.destination;
  }
}

void NavigationMirror::release(bool restore) {
  for (std::size_t unit = 0; unit < devices_.size(); ++unit) {
    auto& device = devices_[unit];
    if (restore && device.saved && device.appliedDocument) {
      setDocument(unit, device.saved->document);
      if (matchesDestination(unit, *device.saved)) select(unit, device.saved->destination);
    }
    device = {};
  }
}
}
