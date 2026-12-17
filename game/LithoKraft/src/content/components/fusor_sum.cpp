// Fusor (JD PlayN 2026-11-01): signal adder. See fusor_sum.h.
#include "fusor_sum.h"
#include <algorithm>
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {
ComponentStep cFusorSum::tick(const ComponentInputs& in, CellState st, ComponentMemory&) const {
  const int f = stFacing(st);
  const int back = lkPinMin(std::max(in.back(f), int(in.switchIn)));
  // 2026-11-04 (JD): back + BOTH sides (was back + the strongest side), capped at 64.
  const int out = std::min(back + lkPinMin(in.left(f)) + lkPinMin(in.right(f)), kMaxSignal);
  return lkLevelStep({out, 0, makeState(out, f, 0, out > 0)}, out);
}
std::string cFusorSum::describe(const BlockDef& d, CellState s) const {
  return litholattice::format("{} | out {} (back + left + right, max 64) | facing {}", d.name, shownLevel(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components