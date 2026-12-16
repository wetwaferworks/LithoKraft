// Readout-only behaviours for blocks driven directly by the signal propagation (signal.cpp).
#include "litholattice/core/format.h"
#include "components.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: lkLampLevel
#include "lithokraft/content/lamp_luts.h"  // 2026-12-04 RGB128 / RGB256

namespace lithokraft::components {
namespace {

class cWire final : public cBlockBehavior {
 public:
  std::string describe(const BlockDef& d, CellState s) const override {
    return litholattice::format("{} | strength {}", d.name, shownLevel(s));
  }
  /// 2026-11-05 (JD): Trace colour property (same path LEDs use via cTorch).
  int colour(const BlockDef& def) const override { return int(def.channel); }
};

/// Plain lamps (LEDs use cTorch): state 1 = lit.
class cOnOff final : public cBlockBehavior {
 public:
  std::string describe(const BlockDef& d, CellState s) const override {
    return litholattice::format("{} | {}", d.name, (s & 1) ? "ON" : "off");
  }
};

class cColorLamp final : public cBlockBehavior {
 public:
  std::string describe(const BlockDef& d, CellState s) const override {
    const int v = lkLampLevel(s);  // 8-bit Trace: the real 0..255 level; off: the 0..64 value
    if (isWideLampTier(d.tier)) {  // 2026-12-04 (JD): direct LUT index, no wrap
      if (!v) return litholattice::format("{} | {} colours | off", d.name, lampColours(d.tier));
      return litholattice::format("{} | {} colours | strength {} -> colour {}", d.name, lampColours(d.tier), v, wideLampIndex(d.tier, v));
    }
    if (!v) return litholattice::format("{} | tier {} | off", d.name, d.tier);
    return litholattice::format("{} | tier {} (wrap) | strength {} -> colour {}", d.name, d.tier, v, colorLampIndex(stValue(s), d.tier));
  }
};

}  // namespace

void registerPassive(const Registrar& add) {
  add("wire", std::make_unique<cWire>());
  add("on_off", std::make_unique<cOnOff>());
  add("color_lamp", std::make_unique<cColorLamp>());
}

}  // namespace lithokraft::components
