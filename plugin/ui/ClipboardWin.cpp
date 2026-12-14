#include "ui/Clipboard.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstring>

namespace xpt::ui {
namespace {
struct ClipboardGuard {
  ~ClipboardGuard() { CloseClipboard(); }
};
}

bool copyText(std::string_view text) {
  // EmptyClipboard needs a window owner for SetClipboardData to succeed.
  HWND owner = GetActiveWindow();
  if (!owner || !OpenClipboard(owner)) return false;
  const ClipboardGuard guard;
  const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
  if (!memory) return false;
  auto* data = static_cast<char*>(GlobalLock(memory));
  if (!data) { GlobalFree(memory); return false; }
  std::memcpy(data, text.data(), text.size());
  data[text.size()] = '\0';
  GlobalUnlock(memory);
  if (EmptyClipboard() && SetClipboardData(CF_TEXT, memory)) return true;
  GlobalFree(memory);
  return false;
}

std::optional<std::string> pasteText(std::size_t maxBytes) {
  if (!OpenClipboard(GetActiveWindow())) return std::nullopt;
  const ClipboardGuard guard;
  const HGLOBAL memory = GetClipboardData(CF_TEXT);
  if (!memory) return std::nullopt;
  const auto* data = static_cast<const char*>(GlobalLock(memory));
  if (!data) return std::nullopt;
  const auto size = std::min<std::size_t>(GlobalSize(memory), maxBytes + 1);
  const auto* end = static_cast<const char*>(std::memchr(data, '\0', size));
  std::optional<std::string> result;
  if (end && end != data) result.emplace(data, end);
  GlobalUnlock(memory);
  return result;
}
}
