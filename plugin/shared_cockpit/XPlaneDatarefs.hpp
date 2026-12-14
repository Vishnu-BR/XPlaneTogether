#pragma once

#include <XPLMDataAccess.h>

#include <string>
#include <vector>

namespace xpt::shared_cockpit {
class OverrideGuard {
 public:
  OverrideGuard() = default;
  ~OverrideGuard();
  OverrideGuard(const OverrideGuard&) = delete;
  OverrideGuard& operator=(const OverrideGuard&) = delete;
  bool set(const char* datarefName, int value, std::string* error = nullptr);
  bool setArrayItem(const char* datarefName, int index, int value);
  void restore() noexcept;
  [[nodiscard]] bool active() const noexcept { return !owned_.empty(); }
 private:
  bool acquire(XPLMDataRef ref, int index, int value);
  struct Owned { XPLMDataRef ref; int index; int original; int written; };
  std::vector<Owned> owned_;
};
}
