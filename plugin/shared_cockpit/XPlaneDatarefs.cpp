#include "shared_cockpit/XPlaneDatarefs.hpp"

#include <algorithm>

namespace xpt::shared_cockpit {
namespace {
bool read(XPLMDataRef ref, int index, int& value) {
  if (index >= 0) return XPLMGetDatavi(ref, &value, index, 1) == 1;
  value = XPLMGetDatai(ref);
  return true;
}

void write(XPLMDataRef ref, int index, int value) {
  if (index >= 0) XPLMSetDatavi(ref, &value, index, 1);
  else XPLMSetDatai(ref, value);
}
}

OverrideGuard::~OverrideGuard() { restore(); }

bool OverrideGuard::set(const char* name, int value, std::string* error) {
  const bool acquired = acquire(XPLMFindDataRef(name), -1, value);
  if (!acquired && error) *error = std::string("Could not acquire simulator override: ") + name;
  return acquired;
}

bool OverrideGuard::setArrayItem(const char* name, int index, int value) {
  return index >= 0 && acquire(XPLMFindDataRef(name), index, value);
}

bool OverrideGuard::acquire(XPLMDataRef ref, int index, int value) {
  const auto type = index < 0 ? xplmType_Int : xplmType_IntArray;
  if (!ref || !XPLMCanWriteDataRef(ref) || !(XPLMGetDataRefTypes(ref) & type)) return false;
  int original{};
  if (!read(ref, index, original)) return false;
  const auto existing = std::find_if(owned_.begin(), owned_.end(), [=](const Owned& item) {
    return item.ref == ref && item.index == index;
  });
  if (existing != owned_.end()) return original == value && existing->written == value;
  if (original != 0) return false;
  owned_.push_back({ref, index, original, value});
  write(ref, index, value);
  int applied{};
  if (read(ref, index, applied) && applied == value) return true;
  owned_.pop_back();
  return false;
}

void OverrideGuard::restore() noexcept {
  for (auto it = owned_.rbegin(); it != owned_.rend(); ++it) {
    int current{};
    if (read(it->ref, it->index, current) && current == it->written)
      write(it->ref, it->index, it->original);
  }
  owned_.clear();
}
}
