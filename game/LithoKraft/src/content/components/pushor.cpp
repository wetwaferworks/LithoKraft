// Pushor (JD 2026-11-12, B9). See pushor.h.
#include "pushor.h"
#include <algorithm>
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
namespace lithokraft::components {
ComponentStep cPushor::tick(const ComponentInputs& in, CellState st, ComponentMemory&) const {
  const int f = stFacing(st);
  // Direct faces only (JD 2026-12-02): back, east, west (horizontal inputs) and bottom (in.pushVert,
  // the block below). The front (resin pushing face) is not read. in.top / the block above and
  // in.pushQuasi (retired QC) do not power it.
  const int p = std::max({in.back(f), in.left(f), in.right(f), in.pushVert});
  const bool powered = p > 0;
  // OPEN: extension distance (and with it spit / push / retract, immovable blocks, resin assemblies).
  return {0, 0, makeState(0, f, in.pushHard ? kPushorAuxHard : 0u, powered)};
}

std::string cPushor::describe(const BlockDef& d, CellState s) const {
  const char* p = !stOn(s) ? "unpowered" : (stAux(s) & kPushorAuxHard) ? "hard powered" : "powered";
  return litholattice::format("{} | {} | push distance OPEN | facing {}", d.name, p, facingName(stFacing(s)));
}
}  // namespace lithokraft::components
