#pragma once

#include "protocol/CockpitPanelWire.hpp"

#include <XPLMDataAccess.h>
#include <XPLMUtilities.h>

#include <chrono>
#include <functional>
#include <optional>
#include <string>

namespace xpt::shared_cockpit {
class ExpandedPanel {
 public:
  using Time = std::chrono::steady_clock::time_point;
  using Send = std::function<bool(protocol::PanelInput)>;

  explicit ExpandedPanel(std::string_view airframe);
  ~ExpandedPanel();
  ExpandedPanel(const ExpandedPanel&) = delete;
  ExpandedPanel& operator=(const ExpandedPanel&) = delete;
  [[nodiscard]] bool ready() const;
  [[nodiscard]] bool mirrorsFlaps() const { return mirrorsFlaps_; }
  [[nodiscard]] std::vector<XPLMCommandRef> bindings() const;
  [[nodiscard]] std::optional<protocol::PanelInput> event(XPLMCommandRef command, XPLMCommandPhase phase) const;
  [[nodiscard]] bool localFeedback(XPLMCommandRef command) const;
  [[nodiscard]] protocol::PanelState capture() const;
  [[nodiscard]] std::vector<std::string> readback(const protocol::PanelState& state) const;
  bool apply(protocol::PanelInput input, Time now);
  bool mirror(const protocol::PanelState& state, Time now, bool restore = false);
  void observe(Time now, const Send& send);
  void tick(Time now);
  void resetInputs();

 private:
  struct Button {
    XPLMCommandRef command{};
    bool held{};
    bool localFeedback{};
    XPLMDataRef guard{};
    int guardIndex{-1};
    std::optional<Time> deadline;
  };
  enum class ValueType { Int, IntArray, Float, FloatArray };
  enum class Sharing { Readback, Mirror, Mouse, HostPosition };
  struct Field {
    XPLMDataRef ref{};
    ValueType type{};
    Sharing sharing{};
    int arrayIndex{};
    float minimum{};
    float step{};
    std::uint16_t steps{};
    const char* status{};
    std::uint16_t observed{protocol::kPanelUnavailable};
    std::optional<std::uint16_t> pending;
    Time expires{};
    bool sent{};
  };
  void addCommand(const char* name, bool held = false, const char* guard = nullptr, int guardIndex = -1,
                  bool localFeedback = false);
  void addField(const char* name, ValueType type, Sharing sharing, int arrayIndex, float minimum,
                float step, std::uint16_t steps, const char* status = nullptr);
  void addC172();
  void addB738();
  void addSf50();
  static std::uint16_t read(const Field& field);
  static bool write(const Field& field, std::uint16_t value);
  static void end(Button& button);
  std::vector<Button> commands_;
  std::vector<Field> fields_;
  XPLMDataRef externalView_{}, localReady_{};
  bool mouseWasDown_{};
  bool mirrorsFlaps_{};
  Time nextPosition_{};
};
}
