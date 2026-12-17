// If-Or (2026-12-02). See ifor.h.
#include "ifor.h"
#include "pin_bands.h"
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {

int iforOpFor(int right, int sop) {
  const int b = int(kIforBand[size_t(satSignal(right))]);  // band table derived from kMaxSignal (pin_bands.h)
  const int s = sop % 6;
  const int useStatic = int(b == 7);
  return useStatic * s + (1 - useStatic) * b;
}

int iforApply(int op, int back, int left) {
  const int a = satSignal(back), b = satSignal(left);
  const int eq = int(a == b);
  const int gt = int(a > b);
  const int lt = int(a < b);
  const int o = op % 6;
  const int t = (o == cIfOr::kEq) * eq + (o == cIfOr::kNe) * (1 - eq) + (o == cIfOr::kGt) * gt + (o == cIfOr::kGe) * (gt | eq) +
                (o == cIfOr::kLt) * lt + (o == cIfOr::kLe) * (lt | eq);
  return t * kMaxSignal;  // t is 0 or 1
}

ComponentStep cIfOr::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  const int back = satSignal(in.back(f)), left = satSignal(in.left(f)), right = satSignal(in.right(f));
  const int sop = staticOp(st);
  const int op = iforOpFor(right, sop);
  const int raw = iforApply(op, back, left);
  const int out = m.prevIn;
  m.prevIn = uint8_t(raw);
  return lkLevelStep({out, 0, makeState(out, f, sop, out > 0)}, out);
}

std::optional<CellState> cIfOr::use(CellState st, ComponentMemory&) const {
  return CellState(makeState(stValue(st), stFacing(st), (staticOp(st) + 1) % 6, stOn(st)));
}

std::string cIfOr::describe(const BlockDef& d, CellState s) const {
  static constexpr const char* kNames[6] = {"==", "!=", ">", ">=", "<", "<="};
  return litholattice::format("{} | static {} | out {} | facing {}", d.name, kNames[staticOp(s)], shownLevel(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
