// PlayB (JD t4343u-t4349u): Routor. See routor.h.
#include "routor.h"
#include "pin_bands.h"
#include <algorithm>
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels
namespace lithokraft::components {
int routorViaMode(const ComponentInputs& in, int staticMode) {
  // Upright Via directly beneath: 0 / none = static aux; otherwise the const band table kRoutorViaBand
  // (pin_bands.h, derived from kMaxSignal; at 64: 1-21 mode 1, 22-42 mode 2, 43-64 mode 3).
  // Side-lying Vias are not presented (gatherInputs). Does not write aux; does not clear the cooldown.
  const int s = satSignal(in.bottomVia);
  const int fromVia = int(kRoutorViaBand[size_t(s)]);
  const int noVia = int(!in.bottomViaValid || s == 0);
  return noVia * staticMode + (1 - noVia) * fromVia;
}

ComponentStep cRoutor::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st), staticMd = mode(st), md = routorViaMode(in, staticMd);
  const int back = std::clamp(in.back(f), 0, kMaxSignal), left = std::clamp(in.left(f), 0, kMaxSignal),
            right = std::clamp(in.right(f), 0, kMaxSignal);
  int a = back, b = 0, bdir = 0;
  if (md == kMode1) b = right;
  else if (md == kMode2) b = left;
  else {  // mode 3: the side path keeps the side that went live first; its output side is never read
    int dir = m.timer & 3, rest = m.timer >> 2;
    if (dir == kToLeft && right > 0) b = right;
    else if (dir == kToRight && left > 0) b = left;
    else {
      if (dir != 0) { dir = 0; rest = 3; }
      if (rest > 0) --rest;
      else if (right > 0) { dir = kToLeft; b = right; }
      else if (left > 0) { dir = kToRight; b = left; }
    }
    m.timer = uint8_t((rest << 2) | dir);
    bdir = b > 0 ? dir : 0;
  }
  // Publish last tick's paths (1-tick delay), queue this tick's.
  // historyHi: bits 0-1 = mode of the values about to be published (m.out after apply);
  // bits 2-3 = mode of the newly queued prevIn/prevSide; bit 4 = kHistPrimed.
  // Via override is not written to aux and does not clear the mode-3 cooldown.
  const int pubMd = int((m.historyHi >> 2) & 3);
  const int outA = m.prevIn, outB = m.prevSide;
  m.history = m.prevClk;
  m.prevIn = uint8_t(a); m.prevSide = uint8_t(b); m.prevClk = uint8_t(bdir);
  m.historyHi = uint16_t(pubMd | (uint16_t(md) << 2) | kHistPrimed);
  const int v = std::max(outA, outB);
  return lkLevelStep({outA, outB, makeState(v, f, staticMd, v > 0)}, v);
}
int cRoutor::emitToward(int dir, CellState st, const ComponentMemory& m) const {
  const int f = stFacing(st);
  // After tick(), bits 0-1 hold the mode that produced the published outs. Bit 4 (kHistPrimed)
  // marks memory that has been ticked; fresh memory / Alt+click (primed == 0) falls back to
  // the static aux mode so hand-built no-Via test memory still works. Branchless: mode 1
  // (value 0) is a valid published mode and must not look like fresh memory.
  const int primed = int((m.historyHi >> 4) & 1);
  const int md = primed * int(m.historyHi & 3) + (1 - primed) * mode(st);
  const int l = dirLeft(f), r = dirRight(f);
  if (md == kMode1) return dir == l ? m.out : dir == f ? m.out2 : 0;
  if (md == kMode2) return dir == r ? m.out : dir == f ? m.out2 : 0;
  if (dir == f) return m.out;
  if (dir == l && m.history == kToLeft) return m.out2;
  if (dir == r && m.history == kToRight) return m.out2;
  return 0;
}
std::optional<CellState> cRoutor::useAlt(CellState st, ComponentMemory& m) const {
  m.prevIn = m.prevSide = m.prevClk = 0; m.history = 0; m.timer = 0; m.historyHi = 0;  // a new routing starts empty (Alt+click still clears the cooldown; Via changes do not)
  return CellState(makeState(0, stFacing(st), (mode(st) + 1) % 3, false));
}
std::string cRoutor::describe(const BlockDef& d, CellState s) const {
  static constexpr const char* kNames[3] = {"mode 1: back -> left, right -> front", "mode 2: back -> right, left -> front",
                                            "mode 3: back -> front, left <-> right"};
  return litholattice::format("{} | {} | out {} | facing {}", d.name, kNames[mode(s)], shownLevel(s), facingName(stFacing(s)));
}
}  // namespace lithokraft::components
