#pragma once

#include <XPLMDataAccess.h>

#include <string>
#include <vector>

namespace xpt::shared_cockpit {
class OverrideGuard {
 public:
  OverrideGuard() = default;
  ~OverrideGuard();
  bool set(const char* datarefName, int value, std::string* error = nullptr);
  void restore() noexcept;
  [[nodiscard]] bool active() const noexcept { return !owned_.empty(); }
 private:
  struct Owned { XPLMDataRef ref; int original; };
  std::vector<Owned> owned_;
};
}
