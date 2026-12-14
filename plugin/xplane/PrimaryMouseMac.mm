#include "xplane/PrimaryMouse.hpp"

#import <AppKit/AppKit.h>

namespace xpt::xplane {
bool primaryMouseDownInSimulator() {
  return NSApp.active && (NSEvent.pressedMouseButtons & 1u) != 0;
}
}
