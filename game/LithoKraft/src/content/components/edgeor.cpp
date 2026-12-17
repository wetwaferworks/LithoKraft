// Edgeor (2026-12-02). See edgeor.h.
#include "edgeor.h"
#include "pin_bands.h"
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {
ComponentStep cEdgeor::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  const int data = int(in.back(f) > 0);
  const int md = mode(st);
  const int prev = m.prevIn & 1;
  const int rising = data & (1 - prev);
  const int falling = (1 - data) & prev;
  const int wantR = (md == kRising) | (md == kBoth);
  const int wantF = (md == kFalling) | (md == kBoth);
  const int edge = (wantR & rising) | (wantF & falling);
  // Pulsor relay: arm on the edge tick, emit the pending pulse next tick (settle cannot cascade).
  const int pending = int(m.prevSide > 0);
  m.prevSide = uint8_t(edge * kMaxSignal);
  m.prevIn = uint8_t(data);
  const int out = pending * kMaxSignal;
  return lkLevelStep({out, 0, makeState(out, f, md, out > 0), out > 0}, out);
}
std::optional<CellState> cEdgeor::use(CellState st, ComponentMemory&) const {
  return CellState(makeState(stValue(st), stFacing(st), (mode(st) + 1) % 3, stOn(st)));
}
std::string cEdgeor::describe(const BlockDef& d, CellState s) const {
  static constexpr const char* kNames[3] = {"Rising", "Falling", "Both"};
  return litholattice::format("{} | {} | out {} | facing {}", d.name, kNames[mode(s)], shownLevel(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
