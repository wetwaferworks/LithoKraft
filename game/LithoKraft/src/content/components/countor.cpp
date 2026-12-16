// Countor (2026-12-02). See countor.h.
#include "countor.h"
#include "pin_bands.h"
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {
int countorCeiling(int right) { return int(kCountorCeiling[size_t(satSignal(right))]); }  // 0 -> kMaxSignal, else itself

ComponentStep cCountor::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  const int ceil = countorCeiling(in.right(f));
  const int down = int(countDown(st));
  const int wrap = 1 - int(clampMode(st));
  const int aux = int(clampMode(st)) * int(kAuxClamp) | down * int(kAuxDown);
  // Lowered ceiling clamps the stored count at once; published output is last tick's value.
  const int cur = minBF(int(m.prevIn), ceil);  // prevIn is 0..255; never negative
  const int stepHigh = int(in.back(f) > 0);
  const int resetHigh = int(in.left(f) > 0);
  const int prevStep = m.prevClk & 1;
  const int prevReset = (m.prevClk >> 1) & 1;
  const int stepEdge = stepHigh & (1 - prevStep);
  const int resetEdge = resetHigh & (1 - prevReset);
  // Saturating step: every intermediate stays in [0, ceil] (ceil <= kMaxSignal); the overflow /
  // underflow flags pick wrap (to 0 / ceil) or clamp (stay on the edge) without wraparound.
  const int incOv = int(cur >= ceil);
  const int decUn = int(cur <= 0);
  const int incNext = incOv * ((1 - wrap) * ceil) + (1 - incOv) * (cur + 1 - incOv);
  const int decNext = decUn * (wrap * ceil) + (1 - decUn) * (cur - 1 + decUn);
  const int stepped = down * decNext + (1 - down) * incNext;
  const int resetVal = down * ceil;
  // RESET wins over STEP in the same tick. No edge: keep the (possibly clamped) count.
  const int next = resetEdge * resetVal + (1 - resetEdge) * (stepEdge * stepped + (1 - stepEdge) * cur);
  const int out = int(m.prevSide);
  m.prevSide = uint8_t(next);
  m.prevIn = uint8_t(next);
  m.prevClk = uint8_t(stepHigh | (resetHigh << 1));
  return lkLevelStep({out, 0, makeState(out, f, aux, out > 0)}, out);
}

std::optional<CellState> cCountor::use(CellState st, ComponentMemory&) const {
  const int aux = (stAux(st) & 7) ^ int(kAuxClamp);
  return CellState(makeState(stValue(st), stFacing(st), aux, stOn(st)));
}

std::optional<CellState> cCountor::useAlt(CellState st, ComponentMemory&) const {
  const int aux = (stAux(st) & 7) ^ int(kAuxDown);
  return CellState(makeState(stValue(st), stFacing(st), aux, stOn(st)));
}

std::string cCountor::describe(const BlockDef& d, CellState s) const {
  return litholattice::format("{} | {} {} | out {} | facing {}", d.name, countDown(s) ? "down" : "up",
                     clampMode(s) ? "clamp" : "wrap", stValue(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
