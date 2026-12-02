// Iffor (Nikki Neon / Cortana sheet, 2026-12-02). Engine id lithokraft:ifor (unchanged, saves stay compatible).
// Player-facing name is Iffor (JD 2026-12-02). Asset filenames stay ifor_*. IFOR in logs.
#pragma once
#include <string>
#include "components.h"
namespace lithokraft::components {
/// Evaluates BACK [op] LEFT and outputs kMaxSignal for true or 0 for false. Colourless (emitChannel 0):
/// the output takes the colour of the net it drives. Timing is 1 tick (own delay line).
/// RIGHT pin, banded style: 0 = static Use-selected operator; 1..kMaxSignal is split into six bands by
/// the const table kIforBand (pin_bands.h). At 64: 1-10 ==; 11-21 !=; 22-32 >; 33-43 >=; 44-53 <; 54-64 <=.
/// Use cycles the static operator (aux bits 0-2, 0..5).
/// These comparison bands are Cortana's If-Or table, not Bitor's AND/OR/XOR/NOR ranges.
class cIfOr final : public cCompBehavior {
 public:
  static constexpr int kEq = 0, kNe = 1, kGt = 2, kGe = 3, kLt = 4, kLe = 5;
  static int staticOp(CellState s) { return int(stAux(s) & 7) % 6; }
  int delayTicks(CellState, int64_t, uint64_t) const override { return 1; }
  bool queuedOutput() const override { return false; }
  ComponentStep tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const override;
  std::optional<CellState> use(CellState st, ComponentMemory&) const override;
  std::string describe(const BlockDef& d, CellState s) const override;
};
/// Op selected by the RIGHT pin strength and the static Use-selected operator (0..5).
int iforOpFor(int right, int staticOp);
/// Branchless compare: kMaxSignal if (back [op] left) else 0.
int iforApply(int op, int back, int left);
}  // namespace lithokraft::components
