#include "xplane/PrimaryMouse.hpp"

#include <windows.h>

namespace xpt::xplane {
bool primaryMouseDownInSimulator() {
  DWORD foregroundProcess{};
  GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
  if (foregroundProcess != GetCurrentProcessId()) return false;
  const int primary = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
  return (GetAsyncKeyState(primary) & 0x8000) != 0;
}
}
