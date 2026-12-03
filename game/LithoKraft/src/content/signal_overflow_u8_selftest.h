// Per-component overflow / saturation tests for the 8-bit Trace upgrade (MCSL-8 phase 2, Master Chief
// 2026-12-02; Herominde's fair-play checklist items 1-2, Data's rules sheet section h test 2). Header-only, like
// signal_sat_u8_selftest.h: signal_selftest.cpp includes it and calls runOverflowU8SelfTest() once.
// Runs in both LK_SIGNAL_U8 states. Every check is named "OVERFLOW <component>: ...". Checks marked
// "U8 GATE" encode the 5:58 PM ET rules (x4 Catchor / Fusor settings, tick settings up to 255, no 127 caps) and
// only run with the switch on. [KNOWN] lines (pre-existing flag-off passthrough, Repeator 255 pending JD) count as
// neither pass nor fail.
// The wire sim itself (signal.cpp) needs the engine world and is covered by Data's harness; the Trace group
// here checks the decay helpers the sim calls.
#pragma once
#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "lithokraft/content/component.h"
#include "lithokraft/content/repeator.h"
#include "lithokraft/content/signal_plane.h"
#include "lithokraft/content/signal_range.h"
#include "lithokraft/content/signal_sat_u8.h"
#include "components/bitor.h"
#include "components/components.h"
#include "components/latchor.h"
#include "components/pin_bands.h"
#include "components/swivelor_detent.h"

namespace lithokraft {
namespace ovf {

struct OvfGroup { int pass = 0, fail = 0, known = 0; };

struct OvfCtx {
  int fails = 0, known = 0;
  std::map<std::string, OvfGroup> groups;
  void check(const std::string& g, bool ok, const std::string& what) {
    std::printf("  [%s] OVERFLOW %s: %s\n", ok ? "PASS" : "FAIL", g.c_str(), what.c_str());
    OvfGroup& r = groups[g];
    if (ok) ++r.pass; else { ++r.fail; ++fails; }
  }
  // Known, documented non-passes: printed as "[KNOWN] ... (known, <label>)", counted as neither pass nor fail (like
  // SKIP). A known case that starts passing prints [PASS] and counts as a pass, so the mark is easy to retire.
  // Labels: "pre-existing" = flag-off behaviour frozen on purpose (Data, 12:20 PM ET Dec 3); "pending" = waits on a
  // design call (JD).
  void known_(const std::string& g, bool ok, const std::string& what, const char* label) {
    OvfGroup& r = groups[g];
    if (ok) { std::printf("  [PASS] OVERFLOW %s: %s\n", g.c_str(), what.c_str()); ++r.pass; return; }
    std::printf("  [KNOWN] OVERFLOW %s: %s (known, %s)\n", g.c_str(), what.c_str(), label);
    ++r.known; ++known;
  }
};

struct OvfCatalog {
  std::vector<std::pair<std::string, std::unique_ptr<cBlockBehavior>>> all;
  const cCompBehavior* get(std::string_view n) const {
    for (const auto& e : all)
      if (e.first == n) return dynamic_cast<const cCompBehavior*>(e.second.get());
    return nullptr;
  }
};

static inline const OvfCatalog& ovfCatalog() {
  static const OvfCatalog c = [] {
    OvfCatalog k;
    const components::Registrar add = [&k](std::string_view n, std::unique_ptr<cBlockBehavior> b) {
      k.all.emplace_back(std::string(n), std::move(b));
    };
    components::registerLogic(add);
    components::registerInputs(add);
    components::registerSound(add);
    return k;
  }();
  return c;
}

enum : int { kPBack = 1, kPLeft = 2, kPRight = 4, kPFront = 8, kPTop = 16, kPRadio = 32, kPLevel = 64, kPSwitch = 128, kPVia = 256 };

static inline ComponentInputs ovfInputs(int f, int pins, int x) {
  ComponentInputs in;
  for (int d = 0; d < 4; ++d) in.ch[size_t(d)] = 1;
  in.repSides = 0xF;
  if (pins & kPBack) in.side[size_t(dirBack(f))] = x;
  if (pins & kPLeft) in.side[size_t(dirLeft(f))] = x;
  if (pins & kPRight) in.side[size_t(dirRight(f))] = x;
  if (pins & kPFront) in.side[size_t(f)] = x;
  if (pins & kPTop) in.top = x;
  if (pins & kPRadio) { in.radioIn = x; in.radioCol = 1; }
  if (pins & kPLevel) in.level[size_t(dirBack(f))] = x;
  if (pins & kPSwitch) in.switchIn = lkClampU8I32(int32_t(x));  // uint8_t field: the API cannot carry over-range
  if (pins & kPVia) { in.bottomVia = x; in.bottomViaValid = true; }
  return in;
}

struct OvfRec {
  int out, out2, level;
  CellState state;
  bool pulse;
  uint8_t mo, mo2, pi, ps, pc, hi, ti, chn, li;
  uint16_t hh;
  bool bc;
  int emit[4];
  bool operator==(const OvfRec&) const = default;
};

/// Fresh memory, `x` on `pins` for 6 ticks then 0 for 4; the sim's bookkeeping (out / out2 bytes) is mirrored.
static inline std::vector<OvfRec> ovfTrace(const cCompBehavior* c, CellState st, int f, int pins, int x) {
  ComponentMemory m{};
  std::vector<OvfRec> r;
  for (int t = 0; t < 10; ++t) {
    const ComponentInputs in = ovfInputs(f, pins, t < 6 ? x : 0);
    const ComponentStep s = c->tick(in, st, m);
    m.out = uint8_t(std::clamp(s.out, 0, 255));
    m.out2 = uint8_t(std::clamp(s.out2, 0, 255));
    m.pulse = s.pulse;
    st = s.state;
    OvfRec q{s.out, s.out2, s.level, s.state, s.pulse, m.out, m.out2, m.prevIn, m.prevSide, m.prevClk, m.history, m.timer,
             m.channel, m.lastIn, m.historyHi, m.beacon, {}};
    for (int d = 0; d < 4; ++d) q.emit[d] = c->emitToward(d, st, m);
    r.push_back(q);
  }
  return r;
}

static inline std::vector<CellState> ovfVariants(const cCompBehavior* c, int f) {
  std::vector<CellState> v;
  for (int u = 0; u < 4; ++u) {
    ComponentMemory m{};
    CellState s = makeState(0, f, 0, false);
    for (int i = 0; i < u; ++i)
      if (auto n = c->use(s, m)) s = *n;
    int done = 0;
    for (int k : {0, 1, 2, 63, 64, 127, 128, 254, 255}) {
      for (; done < k; ++done)
        if (auto n = c->useAlt(s, m)) s = *n;
      if (std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s);
    }
  }
  return v;
}

/// Generic group: range, over-range behaves as kMaxSignal, negative behaves as 0, for every facing, setting
/// variant and input pin pattern.
static inline void ovfGeneric(OvfCtx& cx, const std::string& name, const cCompBehavior* c) {
  static const int kLv[] = {0, 1, 63, 64, 127, 128, 254, 255};
  static const int kPins[] = {kPBack, kPLeft, kPRight, kPFront, kPTop, kPRadio, kPBack | kPLevel, kPSwitch, kPVia,
                              kPLeft | kPRight, kPBack | kPLeft | kPRight, 511};
  bool range = true, over = true, neg = true;
  char bad[3][200] = {"", "", ""};
  for (int f = 0; f < 4; ++f)
    for (CellState st : ovfVariants(c, f))
      for (int pins : kPins) {
        for (int x : kLv)
          for (const OvfRec& q : ovfTrace(c, st, f, pins, x)) {
            bool ok = q.out >= 0 && q.out <= kMaxSignal && q.out2 >= 0 && q.out2 <= 255 &&
                      (q.level == -1 || (q.level >= 0 && q.level <= 255)) && (kSignalU8 || q.level == -1);
            for (int d = 0; d < 4; ++d) ok = ok && q.emit[d] >= 0 && q.emit[d] <= kMaxSignal;
            if (!ok && range) {
              range = false;
              std::snprintf(bad[0], sizeof bad[0], "facing %d pins %d in %d -> out %d out2 %d level %d", f, pins, x, q.out, q.out2, q.level);
            }
          }
        const std::vector<OvfRec> atMax = ovfTrace(c, st, f, pins, kMaxSignal), atZero = ovfTrace(c, st, f, pins, 0);
        for (int x : {kMaxSignal + 1, 256, 1000, INT_MAX})
          if (over && ovfTrace(c, st, f, pins, x) != atMax) {
            over = false;
            std::snprintf(bad[1], sizeof bad[1], "facing %d state %u pins %d in %d differs from in %d", f, unsigned(st), pins, x, kMaxSignal);
          }
        for (int x : {-1, -255, INT_MIN})
          if (neg && ovfTrace(c, st, f, pins, x) != atZero) {
            neg = false;
            std::snprintf(bad[2], sizeof bad[2], "facing %d state %u pins %d in %d differs from in 0", f, unsigned(st), pins, x);
          }
      }
  cx.check(name, range, std::string("outputs, emits and plane level stay in range for inputs 0/1/63/64/127/128/254/255, every facing / setting / pin ") + bad[0]);
  // Inputs outside 0..255 never reach a component from the plane, but checklist item 1 forbids any wrap,
  // including narrowing casts from wider ints. With the switch off the sim clamps at its sampling point
  // (SW-H2), so these two only gate the U8 build; off they print as info.
  const std::string o = std::string("U8 GATE: over-range inputs (kMaxSignal+1, 256, 1000, INT_MAX) behave exactly as kMaxSignal (saturate, no wrap) ") + bad[1];
  const std::string n = std::string("U8 GATE: negative inputs (-1, -255, INT_MIN) behave exactly as 0 ") + bad[2];
  if constexpr (kSignalU8) { cx.check(name, over, o); cx.check(name, neg, n); }
  else {
    // Flag off stays frozen (hashes included): a component that passes an out-of-range input through is a
    // known, pre-existing off-path behaviour (the sim clamps upstream, SW-H2). Not a new failure.
    for (int k = 0; k < 2; ++k) {
      const bool good = k == 0 ? over : neg;
      const std::string& s = k == 0 ? o : n;
      if (good) std::printf("  [info] OVERFLOW %s: off path (sim clamps upstream): ok %s\n", name.c_str(), s.c_str());
      else {
        std::printf("  [KNOWN] OVERFLOW %s: off path (sim clamps upstream): %s (known, pre-existing flag-off passthrough)\n", name.c_str(), s.c_str());
        ++cx.known;
        ++cx.groups[name].known;
      }
    }
  }}

static inline CellState ovfPressAlt(const cCompBehavior* c, CellState s, ComponentMemory& m, int n) {
  for (int i = 0; i < n; ++i)
    if (auto k = c->useAlt(s, m)) s = *k;
  return s;
}

}  // namespace ovf

static inline int runOverflowU8SelfTest() {
  using namespace ovf;
  OvfCtx cx;
  const OvfCatalog& cat = ovfCatalog();
  const int K = kMaxSignal;
  std::printf("  [info] OVERFLOW U8: LK_SIGNAL_U8=%d kMaxSignal=%d components=%d\n", int(kSignalU8), K, int(cat.all.size()));

  // ---- Trace: decay helpers the wire sim calls (lkDecayU8, kSignalDecayPerBlock) and the v3 -> v4 map.
  {
    uint8_t s = uint8_t(K);
    int blocks = 0;
    bool mono = true;
    while (s != 0 && blocks < 1000) { const uint8_t n = lkDecayU8(s, uint8_t(kSignalDecayPerBlock)); mono = mono && n == s - 1; s = n; ++blocks; }
    cx.check("Trace", blocks == K && mono, "full strength decays 1 per block to 0 in exactly kMaxSignal blocks (255 on, 64 off)");
    bool stay = true;
    for (int i = 0; i < 300; ++i) { s = lkDecayU8(s, uint8_t(kSignalDecayPerBlock)); stay = stay && s == 0; }
    cx.check("Trace", stay, "a decayed-out signal stays 0 for 300 more blocks (no wrap to 255)");
    bool map = true;
    for (int v = 0; v < 256; ++v) map = map && int(lkStrengthV3ToV4(uint8_t(v))) == std::min(v * 4, 255);
    cx.check("Trace", map, "v3 -> v4 strength map is x4 saturating at 255 for every byte 0..255");
  }

  // ---- Generic groups: every ticking component the content library registers.
  for (const auto& e : cat.all)
    if (const cCompBehavior* c = dynamic_cast<const cCompBehavior*>(e.second.get())) ovfGeneric(cx, e.first, c);

  const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
  auto tick1 = [&](const cCompBehavior* c, CellState& st, ComponentMemory& m, const ComponentInputs& in) {
    const ComponentStep s = c->tick(in, st, m);
    m.out = uint8_t(std::clamp(s.out, 0, 255));
    m.out2 = uint8_t(std::clamp(s.out2, 0, 255));
    st = s.state;
    return s;
  };
  auto red = []() { ComponentInputs in; for (int d = 0; d < 4; ++d) in.ch[size_t(d)] = 1; return in; };

  // ---- Fan-in: Fusor-Sum adds back + left + right, saturating.
  if (const cCompBehavior* c = cat.get("fusor_sum")) {
    bool ok = true;
    static const int kLv[] = {0, 1, 63, 64, 127, 128, 254, 255, 256, 1000};
    for (int a : kLv)
      for (int b : kLv)
        for (int d : kLv) {
          ComponentMemory m{};
          CellState st = makeState(0, f);
          ComponentInputs in = red();
          in.side[size_t(B)] = a; in.side[size_t(L)] = b; in.side[size_t(R)] = d;
          const int ref = std::min(std::min(a, K) + std::min(b, K) + std::min(d, K), K);
          ok = ok && tick1(c, st, m, in).out == ref;
        }
    cx.check("fusor_sum", ok, "fan-in: back + left + right saturates at kMaxSignal for all 1000 triples of 0..1000 (255+255+255 -> 255)");
  }

  // ---- Repeator: re-boost to kMaxSignal, delays from the table, tick settings.
  if (const cCompBehavior* c = cat.get("repeator")) {
    bool boost = true, delays = true;
    int longest = 0, shortest = 1 << 30;
    CellState st0 = makeState(0, f);
    for (int idx = 0; idx < repeator::kSettings; ++idx) {
      for (int x : {1, 63, 64, 127, 128, 254, 255}) {
        ComponentMemory m{};
        CellState st = st0;
        ComponentInputs in = red();
        in.side[size_t(B)] = x;
        int first = -1;
        for (int t = 0; t < 300 && first < 0; ++t) {
          const ComponentStep s = tick1(c, st, m, in);
          if (s.out > 0) { first = t + 1; boost = boost && s.out == K; }
        }
        delays = delays && first == repeator::delayTicks(st0);
        if (x == 64) { longest = std::max(longest, repeator::delayTicks(st0)); shortest = std::min(shortest, repeator::delayTicks(st0)); }
      }
      ComponentMemory mu{};
      if (auto n = c->use(st0, mu)) st0 = *n;
    }
    cx.check("repeator", boost, "any input 1..255 re-boosts to kMaxSignal (255 on, 64 off)");
    cx.check("repeator", delays, "measured delay equals the setting for all 6 settings and inputs 1..255");
    cx.check("repeator", shortest >= 1, "no setting gives a 0-tick (or negative) delay");
    if constexpr (kSignalU8)
      cx.known_("repeator", longest >= 255, "U8 GATE: longest delay setting reaches 255 ticks (JD 5:58 PM: tick values run up to 255)",
                "expected failure, pending JD design call: Repeator 1-255 delay");
  }

  // ---- Pulsor: relay fires once with the full value; the old bit-7 relay flag in prevIn clashed with 128..255.
  if (const cCompBehavior* c = cat.get("pulsor")) {
    bool once = true, value = true, steady = true;
    int firstBad = -1;
    for (int v = 1; v <= 300; ++v) {
      for (int mode = 0; mode < 2; ++mode) {
        ComponentMemory m{};
        CellState st = makeState(0, f);
        int fires = 0, val = -1;
        for (int t = 0; t < 12; ++t) {
          ComponentInputs in = red();
          in.side[size_t(B)] = (mode == 1 || t == 0) ? v : 0;  // mode 0: one-tick edge; mode 1: held
          const ComponentStep s = tick1(c, st, m, in);
          if (s.out > 0) { ++fires; val = s.out; }
        }
        const bool ok1 = fires == 1, ok2 = val == std::min(v, K);
        if (mode == 0) { once = once && ok1; value = value && ok2; } else steady = steady && ok1 && ok2;
        if ((!ok1 || !ok2) && firstBad < 0) firstBad = v;
      }
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "relay: a one-tick back edge fires exactly once for every data 1..300 (bit-7 relay flag clash) first bad %d", firstBad);
    cx.check("pulsor", once, msg);
    cx.check("pulsor", value, "relay: the pulse carries min(data, kMaxSignal) for every data 1..300 (no wrap at 128)");
    {  // Replica of the pre-87f1810e encoding (relay flag in prevIn bit 7, edge test on prevIn & 127): a held
       // data byte of 128..255 reads as "no previous input" every tick and re-arms. Shown, not asserted.
      int reFires = 0;
      uint8_t prevIn = 0;
      for (int t = 0; t < 12; ++t) { const int data = 128; if (data > 0 && (prevIn & 127) == 0) ++reFires; prevIn = uint8_t(data); }
      std::printf("  [info] OVERFLOW pulsor: old bit-7 encoding replica, held data 128 arms %d times in 12 ticks (1 expected); live code: %s\n",
                  reFires, kSignalU8 ? "flag in beacon byte" : "bit 7 (data <= 64)");
    }    cx.check("pulsor", steady, "relay: a held back value fires exactly once with its full value for every data 1..300");
  }

  // ---- Memor: stores and re-emits the full value.
  if (const cCompBehavior* c = cat.get("memor")) {
    bool keep = true, clear = true;
    for (int v : {1, 63, 64, 127, 128, 254, 255, 256, 1000}) {
      ComponentMemory m{};
      CellState st = makeState(0, f);
      ComponentInputs in = red();
      in.side[size_t(B)] = v;
      tick1(c, st, m, in);
      in.side[size_t(B)] = 0;
      int out = -1;
      for (int t = 0; t < 4; ++t) out = tick1(c, st, m, in).out;
      keep = keep && out == std::min(v, K);
      in.side[size_t(L)] = 10;
      clear = clear && tick1(c, st, m, in).out == 0;
    }
    cx.check("memor", keep, "stores and re-emits min(v, kMaxSignal) for v = 1..1000 (128..255 kept whole with the switch on)");
    cx.check("memor", clear, "a side rising edge clears any stored value to 0");
  }

  // ---- Catchor. Flag on (v2, JD go 2026-12-03): channel 1..255, a fresh block starts on 1 and each Alt+Use adds 1 (wrapping), the
  // back level must EQUAL the channel; with no data line wired the matched level is held and reaches the front 6 ticks in.
  // Flag off: match setting is a x4 setting (JD 5:58 PM): press p catches level min(4p, 255) on, p off.
  if (const cCompBehavior* c = cat.get("catchor")) {
    if constexpr (kSignalU8) {
      bool each = true, top = false;
      int firstBad = -1;
      for (int p = 0; p <= 254; ++p) {
        ComponentMemory m{};
        CellState st = ovfPressAlt(c, makeState(0, f), m, p);
        const int want = p + 1;
        ComponentInputs in = red();
        in.side[size_t(B)] = 0;
        tick1(c, st, m, in);
        in.side[size_t(B)] = want;
        ComponentStep s{};
        for (int t = 0; t < 6; ++t) s = tick1(c, st, m, in);
        const bool ok = m.channel == want && s.out == want;
        each = each && ok;
        if (!ok && firstBad < 0) firstBad = p;
        if (s.out == K) top = true;
      }
      char msg[200];
      std::snprintf(msg, sizeof msg, "channel p + 1 (p Alt+Use presses from a fresh block) catches level p + 1 exactly and holds it after 6 ticks, p = 0..254; first bad p %d", firstBad);
      cx.check("catchor", each, std::string("U8 GATE: ") + msg);
      cx.check("catchor", top, "U8 GATE: the top channel (255) catches a full-strength kMaxSignal input");
    } else {
    bool each = true, top = false;
    int firstBad = -1;
    for (int p = 1; p <= 64; ++p) {
      ComponentMemory m{};
      CellState st = ovfPressAlt(c, makeState(0, f), m, p);
      const int want = lkSetPointLevel(p);
      ComponentInputs in = red();
      in.side[size_t(B)] = 0;
      tick1(c, st, m, in);
      in.side[size_t(B)] = want;
      const ComponentStep s = tick1(c, st, m, in);
      const bool ok = s.out == want;
      each = each && ok;
      if (!ok && firstBad < 0) firstBad = p;
      if (s.out == K) top = true;
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "match setting p (sneak+use presses) catches level %s and emits it, p = 1..64; first bad p %d",
                  kSignalU8 ? "min(4p, 255)" : "p", firstBad);
    cx.check("catchor", each, std::string(kSignalU8 ? "U8 GATE: " : "") + msg);
    cx.check("catchor", top, std::string(kSignalU8 ? "U8 GATE: " : "") + "the top match setting catches a full-strength kMaxSignal input");
    }
  }

  // ---- Fusor (breaker): threshold is a x4 setting; at max a full 255 never trips.
  if (const cCompBehavior* c = cat.get("fusor")) {
    bool each = true;
    int firstBad = -1;
    for (int p = 1; p <= 64; ++p) {
      ComponentMemory m0{};
      const CellState s0 = ovfPressAlt(c, makeState(0, f), m0, p);
      const int thr = lkSetPointLevel(p);
      ComponentMemory m{};
      CellState st = s0;
      ComponentInputs in = red();
      in.side[size_t(B)] = thr;
      const bool passAt = tick1(c, st, m, in).out == thr;
      bool tripAbove = true;
      if (thr < K) {
        ComponentMemory m2{};
        CellState st2 = s0;
        in.side[size_t(B)] = thr + 1;
        tripAbove = tick1(c, st2, m2, in).out == 0;
      }
      each = each && passAt && tripAbove;
      if (!(passAt && tripAbove) && firstBad < 0) firstBad = p;
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "threshold setting p passes exactly level %s and trips one above, p = 1..64; first bad p %d",
                  kSignalU8 ? "min(4p, 255)" : "p", firstBad);
    cx.check("fusor", each, std::string(kSignalU8 ? "U8 GATE: " : "") + msg);
    ComponentMemory m{};
    CellState st = makeState(0, f);
    ComponentInputs in = red();
    in.side[size_t(B)] = K;
    cx.check("fusor", tick1(c, st, m, in).out == K, "default threshold (value 0) passes a full kMaxSignal input untripped");
    ComponentMemory m3{};
    CellState st3 = ovfPressAlt(c, makeState(0, f), m3, 64);
    cx.check("fusor", tick1(c, st3, m3, in).out == K, std::string(kSignalU8 ? "U8 GATE: " : "") + "at the max x4 setting a full kMaxSignal input does not trip");
  }

  // ---- Timer Buffer: reload is a tick count 0 (default 16), 1, 255.
  if (const cCompBehavior* c = cat.get("timer_buffer")) {
    auto run = [&](int reload, int& peak, int& stepsToZero) {
      ComponentMemory m{};
      m.timer = uint8_t(reload);
      CellState st = makeState(0, f);
      ComponentInputs in = red();
      in.side[size_t(B)] = 10;
      peak = tick1(c, st, m, in).out;
      in.side[size_t(B)] = 0;
      stepsToZero = -1;
      for (int t = 1; t <= 600 && stepsToZero < 0; ++t)
        if (tick1(c, st, m, in).out == 0) stepsToZero = t;
    };
    int p0, z0, p1, z1, p2, z2;
    run(0, p0, z0);
    run(1, p1, z1);
    const int top = kSignalU8 ? 255 : K;
    run(top, p2, z2);
    { char m0[200]; std::snprintf(m0, sizeof m0, "reload 0 = default 16: emits level %d (count 16) and counts to 0 in 16 steps (got %d, %d)", lkTimerOutLevel(16), p0, z0);
      cx.check("timer_buffer", p0 == lkTimerOutLevel(16) && z0 == 16, m0); }
    { char m1[200]; std::snprintf(m1, sizeof m1, "reload 1: emits level %d (count 1) and counts to 0 in 1 step (got %d, %d)", lkTimerOutLevel(1), p1, z1);
      cx.check("timer_buffer", p1 == lkTimerOutLevel(1) && z1 == 1, m1); }
    char msg[200];
    std::snprintf(msg, sizeof msg, "reload %d: holds %d and counts to 0 in %d steps (got %d, %d)", top, top, top, p2, z2);
    cx.check("timer_buffer", p2 == top && z2 == top, std::string(kSignalU8 ? "U8 GATE: " : "") + msg);
    int maxReload = 0;
    ComponentMemory m2{};
    CellState s2 = makeState(0, f);
    for (int i = 0; i < 300; ++i) { if (auto n = c->useAlt(s2, m2)) s2 = *n; maxReload = std::max(maxReload, int(m2.timer)); }
    std::snprintf(msg, sizeof msg, "sneak+use reload setting reaches %d (got max %d)", top, maxReload);
    cx.check("timer_buffer", maxReload == top, std::string(kSignalU8 ? "U8 GATE: " : "") + msg);
  }

  // ---- Bitor: control bands follow Data's table; ops saturate.
  {
    bool bands = true, ops = true;
    for (int cc = -5; cc <= 1000; ++cc) {
      const int c = std::clamp(cc, 0, K);
      const int want = kSignalU8 ? c / 64 : (c <= 15 ? 0 : c <= 31 ? 1 : c <= 47 ? 2 : 3);
      bands = bands && components::bitorOpFor(cc) == want;
    }
    static const int kLv[] = {-1, 0, 1, 63, 64, 127, 128, 254, 255, 256, 1000};
    for (int op = 0; op < 4; ++op)
      for (int a : kLv)
        for (int b : kLv) {
          const int r = components::bitorApply(op, a, b);
          ops = ops && r >= 0 && r <= K;
        }
    cx.check("bitor", bands, kSignalU8 ? "control bands 0-63 AND / 64-127 OR / 128-191 XOR / 192-255 NOR, over-range = NOR, negative = AND"
                                       : "control bands 0-15 AND / 16-31 OR / 32-47 XOR / 48-64 NOR, over-range = NOR, negative = AND");
    cx.check("bitor", ops, "AND / OR / XOR / NOR results stay in 0..kMaxSignal for operands -1..1000");
    cx.check("bitor", components::bitorApply(3, 0, 0) == K && components::bitorApply(1, K, K) == K && components::bitorApply(2, K, 0) == K,
             "NOR(0,0), OR(max,max), XOR(max,0) all give exactly kMaxSignal");
  }

  // ---- Dialor / Latchor set-points: position p drives min(4p, 255) on, p off; top position = full strength.
  if (const cCompBehavior* c = cat.get("dialor")) {
    bool each = true, top = false;
    CellState st = makeState(0, f);
    for (int p = 1; p <= 64; ++p) {
      ComponentMemory m{};
      if (auto n = c->use(st, m)) st = *n;
      CellState s = st;
      const ComponentStep k = tick1(c, s, m, red());
      each = each && k.out == lkSetPointLevel(p);
      top = top || k.out == K;
    }
    cx.check("dialor", each, "dial position p = 1..64 emits lkSetPointLevel(p) (min(4p, 255) on, p off)");
    cx.check("dialor", top, "the top dial position emits exactly kMaxSignal");
  }
  if (const cCompBehavior* c = cat.get("fast_latch")) {
    bool top = false, each = true;
    for (int p = 1; p <= 64; ++p) {
      ComponentMemory m{};
      CellState st = ovfPressAlt(c, makeState(0, f), m, p);
      const int conf = components::cLatchor::configured(st);
      const int lv = lkSetPointLevel(conf);
      ComponentInputs in = red();
      in.side[size_t(B)] = lv;
      const ComponentStep k = tick1(c, st, m, in);
      each = each && k.out == lv;
      top = top || k.out == K;
    }
    cx.check("fast_latch", each, "Latchor fires its set level when the back input equals it, every setting");
    cx.check("fast_latch", top, "some Latchor setting fires at exactly kMaxSignal");
  }

  // ---- Radio: transmittor / receivor / dish carry the full strength.
  {
    const cCompBehavior* tx = cat.get("signal_transmittor");
    bool ok = tx != nullptr;
    if (tx) {
      ComponentMemory m{};
      CellState st = makeState(0, f);
      if (auto n = tx->use(st, m)) st = *n;  // beacon
      ok = ok && tick1(tx, st, m, red()).out == K;
      ComponentMemory m2{};
      CellState s2 = makeState(0, f);
      ComponentInputs in = red();
      in.side[size_t(B)] = 1000;
      ok = ok && tick1(tx, s2, m2, in).out == K;
    }
    cx.check("radio", ok, "transmittor beacon broadcasts kMaxSignal; a 1000 input broadcasts kMaxSignal");
    bool rx = true;
    for (const char* n : {"signal_receivor", "dish"})
      if (const cCompBehavior* c = cat.get(n))
        for (int v : {1, 128, 255, 256, 1000}) {
          ComponentMemory m{};
          CellState st = makeState(0, f);
          ComponentInputs in = red();
          in.radioIn = v; in.radioCol = 1;
          rx = rx && tick1(c, st, m, in).out == std::min(v, K);
        }
    cx.check("radio", rx, "receivor and dish pass min(radio strength, kMaxSignal) for 1..1000");
  }

  // ---- Thresholdor: compare pass-through, subtract, read mode at the top of the range.
  if (const cCompBehavior* c = cat.get("thresholdor")) {
    ComponentMemory m{};
    CellState st = makeState(0, f);
    ComponentInputs in = red();
    in.side[size_t(B)] = K;
    bool ok = tick1(c, st, m, in).out == K;
    CellState sub = *c->use(makeState(0, f), m);
    in.side[size_t(L)] = 1;
    ok = ok && tick1(c, sub, m, in).out == K - 1;
    CellState rd = *c->useAlt(makeState(0, f), m);
    ComponentInputs in2 = red();
    in2.level[size_t(B)] = K;
    ok = ok && tick1(c, rd, m, in2).out == K;
    cx.check("thresholdor", ok, "compare passes kMaxSignal; subtract kMaxSignal - 1 = kMaxSignal - 1; read mode passes a kMaxSignal level");
  }

  // ---- Band tables at 255 (Data's pins; light cross-check from the rules sheet section e).
  if constexpr (kSignalU8) {
    using namespace components;
    const bool ifor = kIforBand[0] == 7 && kIforBand[1] == 0 && kIforBand[42] == 0 && kIforBand[43] == 1 && kIforBand[85] == 1 &&
                      kIforBand[86] == 2 && kIforBand[127] == 2 && kIforBand[128] == 3 && kIforBand[170] == 3 &&
                      kIforBand[171] == 4 && kIforBand[212] == 4 && kIforBand[213] == 5 && kIforBand[255] == 5;
    const bool via = kRoutorViaBand[0] == -1 && kRoutorViaBand[1] == 0 && kRoutorViaBand[85] == 0 && kRoutorViaBand[86] == 1 &&
                     kRoutorViaBand[170] == 1 && kRoutorViaBand[171] == 2 && kRoutorViaBand[255] == 2;
    const bool ceil = kCountorCeiling[0] == 255 && kCountorCeiling[1] == 1 && kCountorCeiling[255] == 255;
    cx.check("ifor", ifor, "If-Or RIGHT bands at 255: 0 static, 1-42 ==, 43-85 !=, 86-127 >, 128-170 >=, 171-212 <, 213-255 <=");
    cx.check("routor", via, "Routor Via bands at 255: 0 static, 1-85 / 86-170 / 171-255");
    cx.check("countor", ceil, "Countor ceiling at 255: 0 -> 255, 1..255 = self");
    // Swivelor detents (0 / 16 / 32 / 64 stated at 64): x4 rule -> 0 / 64 / 128 / 255.
    const bool sw = components::swivelorDetentQuarter(64) == 1 && components::swivelorDetentQuarter(128) == 2 &&
                    components::swivelorDetentQuarter(255) == 3;
    cx.check("swivelor", sw, "U8 GATE: detents scale x4 (64 / 128 / 255 = quarter 1 / 2 / 3; stated 16 / 32 / 64 at the old range)");
  }

  int total = 0;
  for (const auto& g : cx.groups) {
    std::printf("  [info] OVERFLOW U8 group %s: %d pass / %d fail / %d known\n", g.first.c_str(), g.second.pass, g.second.fail, g.second.known);
    total += g.second.pass + g.second.fail;
  }
  std::printf("  [info] OVERFLOW U8 total: %d checks, %d fail, %d known (LK_SIGNAL_U8=%d)\n", total, cx.fails, cx.known, int(kSignalU8));
  return cx.fails;
}

}  // namespace lithokraft
