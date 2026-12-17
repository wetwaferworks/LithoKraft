// Latchor (2026-10-31, JD; was cFastLatch in logic_components.cpp).
#include "latchor.h"
#include <cstdlib>
#include "litholattice/core/format.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels

namespace lithokraft::components {

// Encoding keeps the legacy Fast Latch states bit-identical (sim goldens): the default value 64 is
// stored as the old output (0 off / 64 on); a value 1..63 is stored as itself in both states.
int cLatchor::configured(CellState s) {
  const int v = stValue(s);
  return v > 0 && v < kSetPointMax ? v : kSetPointMax;
}
static CellState encodeLatchor(int value, int facing, bool on) {
  return makeState(value >= kSetPointMax ? (on ? kSetPointMax : 0) : value, facing, 0, on);
}
ComponentStep cLatchor::tick(const ComponentInputs& in, CellState st, ComponentMemory& m) const {
  const int f = stFacing(st);
  // 2026-10-31 (JD): the Latchor fires only on a tick whose back input is EXACTLY its set value
  // (1..64); any other value outputs nothing. LL_LATCHOR_MATCH=0 restores the old toggle latch.
  static const bool match = [] { const char* e = std::getenv("LL_LATCHOR_MATCH"); return !(e && e[0] == '0'); }();
  if (match) {
    const int v = configured(st), lv = lkSetPointLevel(v);  // 8-bit Trace: set-point position -> level
    const bool hit = lkPinIn(in.back(f)) == lv;
    m.prevIn = hit;
    return lkPublishLevel({hit ? lv : 0, 0, encodeLatchor(v, f, hit)}, hit ? lv : 0);
  }
  const bool high = in.back(f) > 0;
  const bool on = (high && !m.prevIn) ? !stOn(st) : stOn(st);
  m.prevIn = high;
  const int v = configured(st);
  const int lv = on ? lkSetPointLevel(v) : 0;
  return lkPublishLevel({lv, 0, encodeLatchor(v, f, on)}, lv);
}
std::optional<CellState> cLatchor::useAlt(CellState st, ComponentMemory& /*m*/) const {
  return encodeLatchor(configured(st) % kSetPointMax + 1, stFacing(st), stOn(st));
}
std::string cLatchor::describe(const BlockDef& d, CellState s) const {
  return litholattice::format("{} | {} | value {} | facing {} | sneak+use: set value", d.name, stOn(s) ? "ON" : "off",
                     kSignalU8 ? litholattice::format("{} (level {})", configured(s), lkSetPointLevel(configured(s))) : litholattice::format("{}", configured(s)), facingName(stFacing(s)));
}

}  // namespace lithokraft::components
