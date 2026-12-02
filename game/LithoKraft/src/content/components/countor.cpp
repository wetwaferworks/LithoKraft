// Countor (2026-12-02). See countor.h.
#include "countor.h"
#include <algorithm>
#include <format>
#include "lithokraft/content/signal.h"
namespace lithokraft::components {
int countorCeiling(int right) {
  const int r = std::clamp(right, 0, kMaxSignal);
  return r == 0 ? kMaxSignal : r;
}

ComponentStep cCountor::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  const int ceil = countorCeiling(in.right(f));
  const int down = countDown(st) ? 1 : 0;
  const int wrap = clampMode(st) ? 0 : 1;
  const int aux = (clampMode(st) ? int(kAuxClamp) : 0) | (down ? int(kAuxDown) : 0);
  // Lowered ceiling clamps the stored count at once; published output is last tick's value.
  int cur = int(m.prevIn);
  cur = cur > ceil ? ceil : cur;
  cur = cur < 0 ? 0 : cur;
  const int stepHigh = in.back(f) > 0 ? 1 : 0;
  const int resetHigh = in.left(f) > 0 ? 1 : 0;
  const int prevStep = m.prevClk & 1;
  const int prevReset = (m.prevClk >> 1) & 1;
  const int stepEdge = stepHigh & (1 - prevStep);
  const int resetEdge = resetHigh & (1 - prevReset);
  const int inc = cur + 1;
  const int dec = cur - 1;
  const int incOv = inc > ceil ? 1 : 0;
  const int decUn = dec < 0 ? 1 : 0;
  const int incNext = incOv ? (wrap ? 0 : ceil) : inc;
  const int decNext = decUn ? (wrap ? ceil : 0) : dec;
  const int stepped = down ? decNext : incNext;
  const int resetVal = down ? ceil : 0;
  // RESET wins over STEP in the same tick. No edge: keep the (possibly clamped) count.
  const int next = resetEdge ? resetVal : (stepEdge ? stepped : cur);
  const int out = int(m.prevSide);
  m.prevSide = uint8_t(next);
  m.prevIn = uint8_t(next);
  m.prevClk = uint8_t(stepHigh | (resetHigh << 1));
  return {out, 0, makeState(out, f, aux, out > 0)};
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
  return std::format("{} | {} {} | out {} | facing {}", d.name, countDown(s) ? "down" : "up",
                     clampMode(s) ? "clamp" : "wrap", stValue(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
