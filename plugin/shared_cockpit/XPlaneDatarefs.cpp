#include "shared_cockpit/XPlaneDatarefs.hpp"

#include <algorithm>

namespace xpt::shared_cockpit {
OverrideGuard::~OverrideGuard() { restore(); }
bool OverrideGuard::set(const char* name, int value, std::string* error) {
  XPLMDataRef ref = XPLMFindDataRef(name); if (!ref) { if (error) *error = std::string("missing dataref: ") + name; return false; }
  if (!XPLMCanWriteDataRef(ref)) { if (error) *error = std::string("read-only dataref: ") + name; return false; }
  auto existing = std::find_if(owned_.begin(), owned_.end(), [ref](const Owned& entry) { return entry.ref == ref; });
  if (existing == owned_.end()) owned_.push_back({ref, XPLMGetDatai(ref)});
  XPLMSetDatai(ref, value); return true;
}
void OverrideGuard::restore() noexcept { for (auto it = owned_.rbegin(); it != owned_.rend(); ++it) XPLMSetDatai(it->ref, it->original); owned_.clear(); }
}
