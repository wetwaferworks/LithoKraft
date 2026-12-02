// Countor (Nikki Neon / Cortana sheet, 2026-12-02). Engine id lithokraft:countor. Spelling is COUNTOR.
#pragma once
#include <string>
#include "components.h"
namespace lithokraft::components {
/// Event-driven counter, 0 to kMaxSignal (64). Timing is 1 tick (own delay line).
/// BACK (STEP): rising edge (0 to >0) steps by 1.
/// LEFT (RESET): rising edge resets to 0, or to the ceiling in Count-Down mode. RESET wins over STEP.
/// RIGHT (CEILING N): 1..kMaxSignal; an unpowered pin (0) means kMaxSignal (table kCountorCeiling,
/// pin_bands.h). A lowered ceiling clamps the stored count
/// at once; the published output updates on the next tick. Wrap / clamp applies on the next step.
/// Use toggles Wrap (default) or Clamp (aux bit 0). Sneak+Use toggles Count Up (default) or Count Down
/// (aux bit 1). Internal count + prev_step / prev_reset flags live in ComponentMemory.
class cCountor final : public cCompBehavior {
 public:
  static constexpr unsigned kAuxClamp = 1u, kAuxDown = 2u;
  static bool clampMode(CellState s) { return (stAux(s) & kAuxClamp) != 0; }
  static bool countDown(CellState s) { return (stAux(s) & kAuxDown) != 0; }
  int delayTicks(CellState, int64_t, uint64_t) const override { return 1; }
  bool queuedOutput() const override { return false; }
  ComponentStep tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const override;
  std::optional<CellState> use(CellState st, ComponentMemory&) const override;
  std::optional<CellState> useAlt(CellState st, ComponentMemory&) const override;
  std::string describe(const BlockDef& d, CellState s) const override;
};
int countorCeiling(int right);
}  // namespace lithokraft::components
