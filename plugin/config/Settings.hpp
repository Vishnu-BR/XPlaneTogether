#pragma once

#include "protocol/SessionWire.hpp"

#include <filesystem>

namespace xpt::config {
struct Settings {
  protocol::PilotIdentity pilot;
  std::string rememberedPeer;
  int updateHz{30};
  int interpolationMs{};  // Zero selects measured network latency and jitter.
  bool nameTags{true};
  bool rememberPeer{};
  bool debugLogging{};
};

[[nodiscard]] Settings readSettings(const std::filesystem::path& path);
[[nodiscard]] bool saveSettings(const std::filesystem::path& path, const Settings& settings);
}
