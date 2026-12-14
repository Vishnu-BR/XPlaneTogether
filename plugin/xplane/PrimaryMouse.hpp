#pragma once

namespace xpt::xplane {
#if APL || IBM
bool primaryMouseDownInSimulator();
#else
inline bool primaryMouseDownInSimulator() { return false; }
#endif
}
