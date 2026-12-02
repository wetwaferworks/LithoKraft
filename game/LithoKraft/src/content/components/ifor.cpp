// If-Or (2026-12-02). See ifor.h.
#include "ifor.h"
#include <algorithm>
#include <format>
#include "lithokraft/content/signal.h"
namespace lithokraft::components {
namespace {
int clampStrength(int v) { return std::clamp(v, 0, kMaxSignal); }
// Band table (index = RIGHT 0..64): 7 = use static op, else 0..5.
constexpr uint8_t kBand[65] = {
    7,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,              // 1-10 ==
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,           // 11-21 !=
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,           // 22-32 >
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,           // 33-43 >=
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4,              // 44-53 <
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5            // 54-64 <=
};
}  // namespace

int iforOpFor(int right, int sop) {
  const int r = clampStrength(right);
  const int b = kBand[r];
  const int s = sop % 6;
  return b == 7 ? s : b;
}

int iforApply(int op, int back, int left) {
  const int a = clampStrength(back), b = clampStrength(left);
  const int eq = int(a == b);
  const int gt = int(a > b);
  const int lt = int(a < b);
  const int o = op % 6;
  const int t = (o == cIfOr::kEq) * eq + (o == cIfOr::kNe) * (1 - eq) + (o == cIfOr::kGt) * gt + (o == cIfOr::kGe) * (gt | eq) +
                (o == cIfOr::kLt) * lt + (o == cIfOr::kLe) * (lt | eq);
  return t ? kMaxSignal : 0;
}

ComponentStep cIfOr::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  const int back = clampStrength(in.back(f)), left = clampStrength(in.left(f)), right = clampStrength(in.right(f));
  const int sop = staticOp(st);
  const int op = iforOpFor(right, sop);
  const int raw = iforApply(op, back, left);
  const int out = m.prevIn;
  m.prevIn = uint8_t(raw);
  return {out, 0, makeState(out, f, sop, out > 0)};
}

std::optional<CellState> cIfOr::use(CellState st, ComponentMemory&) const {
  return CellState(makeState(stValue(st), stFacing(st), (staticOp(st) + 1) % 6, stOn(st)));
}

std::string cIfOr::describe(const BlockDef& d, CellState s) const {
  static constexpr const char* kNames[6] = {"==", "!=", ">", ">=", "<", "<="};
  return std::format("{} | static {} | out {} | facing {}", d.name, kNames[staticOp(s)], stValue(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
