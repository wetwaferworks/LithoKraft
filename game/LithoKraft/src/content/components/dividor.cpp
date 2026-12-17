// Dividor (JD 2026-11-05): signal halver. See dividor.h.
#include "dividor.h"
#include <algorithm>
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {
ComponentStep cDividor::tick(const ComponentInputs& in, CellState st, ComponentMemory&) const {
  const int f = stFacing(st);
  const int back = std::clamp(int(in.back(f)), 0, kMaxSignal);
  const int out = back >> 1;  // floor(back / 2): 64 -> 32, 3 -> 1, 1 -> 0, 0 -> 0
  return lkLevelStep({out, 0, makeState(out, f, 0, out > 0)}, out);
}
std::string cDividor::describe(const BlockDef& d, CellState s) const {
  return litholattice::format("{} | out {} (back / 2, rounded down) | facing {}", d.name, shownLevel(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
