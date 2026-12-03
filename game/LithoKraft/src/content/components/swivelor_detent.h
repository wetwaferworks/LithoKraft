// Swivelor detents (JD 2026-11-11 design session section 4, STATED): strength 0 / 16 / 32 / 64, one quarter
// turn each, 0 = home / default; heading clockwise viewed from above (CloudAtlas row B: 0 north = front,
// 16 east, 32 south, 64 west). Any other strength is not a stated detent -> -1 (OPEN).
// 8-bit Trace (LK_SIGNAL_U8, 2026-12-03): the detents are LEVELS x4 saturating: 0 / 64 / 128 / 255. The Swivelor's
// state keeps the 0..64 position (as every save); callers pass lkSetPointLevel(position). Off: unchanged.
#pragma once
#include "lithokraft/content/signal_range.h"
namespace lithokraft::components {
constexpr int swivelorDetentQuarter(int strength) {
  constexpr int d1 = kSignalU8 ? 64 : 16, d2 = kSignalU8 ? 128 : 32, d3 = kSignalU8 ? 255 : 64;
  return strength == 0 ? 0 : strength == d1 ? 1 : strength == d2 ? 2 : strength == d3 ? 3 : -1;
}
}  // namespace lithokraft::components
