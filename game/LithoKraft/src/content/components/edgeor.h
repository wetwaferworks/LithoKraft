// Edgeor (Nikki Neon / Cortana sheet, 2026-12-02): rising / falling / both 1-tick pulse.
// Engine id lithokraft:ifor is If-Or; this is lithokraft:edgeor. Spelling is EDGEOR.
#pragma once
#include <string>
#include "components.h"
namespace lithokraft::components {
/// BACK = input; LEFT and RIGHT do nothing; FRONT emits a 1-tick pulse of strength kMaxSignal (64).
/// Use cycles Rising (0 to >0), Falling (>0 to 0), Both. Mode in aux bits 0-1 (0 Rising, 1 Falling, 2 Both).
/// prev_nonzero lives in ComponentMemory (prevIn bit 0). Delay matches Pulsor relay's own arm:
/// the edge is armed this tick and published next tick (queuedOutput false; no shared queue on top).
class cEdgeor final : public cCompBehavior {
 public:
  static constexpr int kRising = 0, kFalling = 1, kBoth = 2;
  static int mode(CellState s) { const int v = int(stAux(s) & 3); return v > kBoth ? kRising : v; }
  int delayTicks(CellState, int64_t, uint64_t) const override { return 1; }
  bool queuedOutput() const override { return false; }
  ComponentStep tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const override;
  std::optional<CellState> use(CellState st, ComponentMemory&) const override;
  std::string describe(const BlockDef& d, CellState s) const override;
};
}  // namespace lithokraft::components
