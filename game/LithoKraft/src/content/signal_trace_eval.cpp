// LithoKraft 8-bit Trace evaluation T01-T22 (Mr Data, Training & Evaluation, 2026-12-14). Evaluation only, not shipped.
// Headless entry: LithoKraft --trace-eval. Answer key derived from source at commit 1d19db41 (components/*.cpp,
// logic_components.cpp, signal_plane.h, pin_bands.h). Each circuit is ticked the way the sim drives a component
// (m.out = published output, state carried), plus live cSignalSim rigs for the Dialor and the Trace decay (T01, T02).
// The whole suite runs twice; the run hash must match (determinism).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "lithokraft/content/component.h"
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"
#include "lithokraft/content/repeator.h"
#include "components/countor.h"
#include "components/edgeor.h"
#include "components/ifor.h"
#include "components/bitor.h"

namespace lithokraft {
int runTraceEval();

namespace {
struct Rec { std::string id, what; long long want, got; };
struct Suite {
  std::vector<Rec> rows;
  uint64_t hash = 1469598103934665603ull;
  void mix(long long v) { hash ^= uint64_t(v) + 0x9e3779b97f4a7c15ull; hash *= 1099511628211ull; }
  void check(const char* id, const std::string& what, long long want, long long got) { rows.push_back({id, what, want, got}); mix(got); }
};

ComponentInputs pins(int f, int back, int left, int right) {
  ComponentInputs in;
  in.side[dirBack(f)] = back; in.side[dirLeft(f)] = left; in.side[dirRight(f)] = right;
  return in;
}

struct Rig {
  const cCompBehavior* b; CellState st; ComponentMemory m{}; ComponentStep k{}; Suite* s;
  Rig(Suite* su, BlockId id, CellState st0) : b(cBehaviorCatalog::get().component(id)), st(st0), s(su) {}
  int tick(const ComponentInputs& in) {
    if (!b) return -999;
    k = b->tick(in, st, m);
    m.out = uint8_t(std::clamp(k.out, 0, int(kMaxSignal))); m.out2 = uint8_t(std::clamp(k.out2, 0, int(kMaxSignal)));
    st = k.state; s->mix(k.out); s->mix(k.level);
    return k.out;
  }
  int run(const ComponentInputs& in, int n) { int o = 0; for (int i = 0; i < n; ++i) o = tick(in); return o; }
  int level() const { return k.level; }
};

std::string S(const char* fmt, long long a = 0, long long b = 0, long long c = 0) { char buf[160]; std::snprintf(buf, sizeof buf, fmt, a, b, c); return buf; }

void runAll(Suite& s) {
  const int f = 0;  // facing north: back = south, left = west, right = east
  const int E[5] = {0, 1, 127, 128, 255};
  // T01 constants: Dialor positions 0, 1, 32, 64 -> level x4 saturating
  { const int d[4] = {0, 1, 32, 64}, want[4] = {0, 4, 128, 255};
    for (int i = 0; i < 4; ++i) { Rig r(&s, kDialor, makeState(d[i], f)); const int o = r.tick(pins(f, 0, 0, 0));
      s.check("T01", S("Dialor dial %lld out", d[i]), want[i], o); s.check("T01", S("Dialor dial %lld readout", d[i]), want[i], r.level()); }
    Rig r(&s, kDialor, makeState(32, f)); s.check("T01", "Dialor dial 32 inhibited by back 255 -> 0", 0, r.tick(pins(f, 255, 0, 0))); }
  // T01 + T02 live sim: Dialor 32 (east-facing) into a 140-block red Trace run; plane level per block
  { ChunkMap w; w.setRegistry(&blockRegistry());
    for (int cx = 0; cx < 11; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = 0; w.insert(std::move(col)); }
    const int y = 20;
    for (int x = 0; x < 170; ++x) w.set(x, y - 1, 8, kWaferSilicon);
    w.set(0, y, 8, kDialor); w.setState(0, y, 8, makeState(32, 1));
    for (int x = 1; x <= 140; ++x) w.set(x, y, 8, kRedTrace);
    cSignalSim sim; sim.scan(w);
    const cSignalSim::DirtyFn none = [](int, int, int) {};
    for (int i = 0; i < 40; ++i) sim.tick(w, 0, 0, 100, none);
    const ComponentMemory* dm = sim.debugMem(0, y, 8);
    s.check("T01", "live Dialor dial 32 out (cSignalSim)", 128, dm ? int(dm->out) : -1);
    const int blk[6] = {0, 1, 2, 126, 127, 128}, want[6] = {128, 127, 126, 2, 1, 0};
    for (int i = 0; i < 6; ++i) s.check("T02", S("live Trace block %lld level", blk[i]), want[i], lkWireStrength(w, 1 + blk[i], y, 8)); }
  // T03 if/else: Multiplexor (unsplit) A = back, B = right, control = left
  for (int a : E) { Rig r(&s, kRedirector, makeState(0, f));
    s.check("T03", S("mux A=%lld B=255 ctrl 0 -> A", a), a, r.tick(pins(f, a, 0, 255)));
    s.check("T03", S("mux A=%lld B=255 ctrl 255 -> B", a), 255, r.tick(pins(f, a, 255, 255)));
    s.check("T03", S("mux A=%lld B=255 ctrl 1 -> B", a), 255, r.tick(pins(f, a, 1, 255))); }
  // T04 Iffor: every static op on the plan's sample pairs, plus == over the edge grid (1-tick delay: read 2nd tick)
  { const int P[6][2] = {{0, 0}, {1, 0}, {127, 128}, {128, 128}, {255, 128}, {200, 199}};
    const char* on[6] = {"==", "!=", ">", ">=", "<", "<="};
    for (int op = 0; op < 6; ++op) for (auto& p : P) {
      const int a = p[0], b = p[1];
      const bool t = op == 0 ? a == b : op == 1 ? a != b : op == 2 ? a > b : op == 3 ? a >= b : op == 4 ? a < b : a <= b;
      Rig r(&s, kIfOr, makeState(0, f, op)); const int o = r.run(pins(f, a, b, 0), 2);
      s.check("T04", S("Iffor %lld ", a) + on[op] + S(" %lld (static, pin 0)", b), t ? 255 : 0, o); }
    for (int a : E) for (int b : E) { Rig r(&s, kIfOr, makeState(0, f, 0));
      s.check("T04", S("Iffor == grid %lld,%lld", a, b), a == b ? 255 : 0, r.run(pins(f, a, b, 0), 2)); }
    const int band[6] = {1, 43, 86, 128, 171, 213};  // banded RIGHT pin, first value of each band
    for (int op = 0; op < 6; ++op) { Rig r(&s, kIfOr, makeState(0, f, 0));
      const int a = 128, b = 127; const bool t = op == 0 ? a == b : op == 1 ? a != b : op == 2 ? a > b : op == 3 ? a >= b : op == 4 ? a < b : a <= b;
      s.check("T04", S("Iffor 128 op 127 via RIGHT pin %lld (band op %lld)", band[op], op), t ? 255 : 0, r.run(pins(f, a, b, band[op]), 2)); }
    { Rig r(&s, kIfOr, makeState(0, f, 0)); r.tick(pins(f, 9, 9, 0));
      s.check("T04", "Iffor delay: first tick after a true compare still 0", 0, r.k.out); } }
  // T05 if (A >= B) then 180 else 40: Iffor static >= feeds the Multiplexor control
  { const int P[2][2] = {{200, 199}, {127, 128}}, want[2] = {180, 40};
    for (int i = 0; i < 2; ++i) { Rig c(&s, kIfOr, makeState(0, f, 3)); const int cond = c.run(pins(f, P[i][0], P[i][1], 0), 2);
      Rig m(&s, kRedirector, makeState(0, f)); const int o = m.tick(pins(f, 40, cond, 180));
      s.check("T05", S("if (%lld >= %lld) 180 else 40", P[i][0], P[i][1]), want[i], o); } }
  // T06-T09 Bitor: control bands 0-63 AND, 64-127 OR, 128-191 XOR, 192-255 NOR; 2-tick delay (settle 3 ticks)
  auto runBitor = [&](int ctrl, int west, int east) { Rig r(&s, kBitor, makeState(0, f)); return r.run(pins(f, ctrl, west, east), 3); };
  { struct B { const char* id; int c1, c2; int (*fn)(int, int); };
    const B ops[4] = {{"T06", 0, 63, [](int a, int b) { return a & b; }}, {"T07", 64, 127, [](int a, int b) { return std::min(255, a | b); }},
                      {"T08", 128, 191, [](int a, int b) { return std::min(255, a ^ b); }}, {"T09", 192, 255, [](int a, int b) { return (~(a | b)) & 255; }}};
    const int P[7][2] = {{0, 0}, {0, 255}, {255, 0}, {255, 255}, {192, 80}, {128, 127}, {255, 1}};
    for (auto& o : ops) for (int c : {o.c1, o.c2}) for (auto& p : P)
      s.check(o.id, S("Bitor ctrl %lld: %lld op %lld", c, p[0], p[1]), o.fn(p[0], p[1]), runBitor(c, p[0], p[1]));
    s.check("T09", "NOR as NOT, boolean 0 -> 255", 255, runBitor(255, 0, 0));
    s.check("T09", "NOR as NOT, boolean 255 -> 0", 0, runBitor(255, 255, 0));
    s.check("T09", "NOR with east 0 on 128 -> 127 (bitwise, not boolean)", 127, runBitor(255, 128, 0)); }
  // T10 chain: (192 AND 80) OR 128, then >= 128 (static op and banded RIGHT pin 128)
  { const int a1 = runBitor(0, 192, 80); s.check("T10", "stage 1: 192 AND 80", 64, a1);
    const int a2 = runBitor(64, a1, 128); s.check("T10", "stage 2: 64 OR 128", 192, a2);
    Rig c(&s, kIfOr, makeState(0, f, 3)); s.check("T10", "stage 3: 192 >= 128 (static >=)", 255, c.run(pins(f, a2, 128, 0), 2));
    Rig c2(&s, kIfOr, makeState(0, f, 0)); s.check("T10", "stage 3: 192 >= 128 (RIGHT pin 128 = >= band)", 255, c2.run(pins(f, a2, 128, 128), 2)); }
  // T11 Dividor x3 on 255, plus edges
  { int v = 255; const int want[3] = {127, 63, 31};
    for (int i = 0; i < 3; ++i) { Rig r(&s, kDividor, makeState(0, f)); v = r.tick(pins(f, v, 0, 0)); s.check("T11", S("Dividor stage %lld", i + 1), want[i], v); }
    for (int e : E) { Rig r(&s, kDividor, makeState(0, f)); s.check("T11", S("Dividor %lld / 2", e), e >> 1, r.tick(pins(f, e, 0, 0))); } }
  // T12 Thresholdor compare, one ref (right = 128): pass if v >= 128; readout shows the back input v
  for (int v : E) { Rig r(&s, kThresholdor, makeState(0, f)); const int o = r.tick(pins(f, v, 0, 128));
    s.check("T12", S("Thresholdor compare v=%lld ref 128", v), v >= 128 ? v : 0, o); s.check("T12", S("Thresholdor readout (input) v=%lld", v), v, r.level()); }
  { Rig r(&s, kThresholdor, makeState(0, f)); s.check("T12", "Thresholdor window 100..200, v=150", 150, r.tick(pins(f, 150, 100, 200)));
    Rig r2(&s, kThresholdor, makeState(0, f)); s.check("T12", "Thresholdor window 100..200, v=201", 0, r2.tick(pins(f, 201, 100, 200)));
    Rig r3(&s, kThresholdor, makeState(0, f)); s.check("T12", "Thresholdor no refs, v=127 passes", 127, r3.tick(pins(f, 127, 0, 0))); }
  // T13 Thresholdor subtract: max(0, v - max(left, right))
  { const int P[3][2] = {{255, 128}, {127, 128}, {128, 128}};
    for (auto& p : P) { Rig r(&s, kThresholdor, makeState(0, f, 1)); const int o = r.tick(pins(f, p[0], p[1], 0));
      s.check("T13", S("Thresholdor subtract %lld - %lld", p[0], p[1]), std::max(0, p[0] - p[1]), o); s.check("T13", S("Thresholdor subtract readout %lld - %lld", p[0], p[1]), std::max(0, p[0] - p[1]), r.level()); } }
  // T14 Memor: write 128, hold, overwrite 255, side clear
  { Rig r(&s, kMemor, makeState(0, f));
    s.check("T14", "Memor write 128", 128, r.tick(pins(f, 128, 0, 0)));
    s.check("T14", "Memor hold after input gone", 128, r.tick(pins(f, 0, 0, 0)));
    s.check("T14", "Memor readout while holding", 128, r.level());
    s.check("T14", "Memor overwrite 255", 255, r.tick(pins(f, 255, 0, 0)));
    r.tick(pins(f, 0, 0, 0));
    s.check("T14", "Memor side rising edge clears", 0, r.tick(pins(f, 0, 255, 0)));
    s.check("T14", "Memor stays empty", 0, r.tick(pins(f, 0, 0, 0)));
    Rig r1(&s, kMemor, makeState(0, f)); s.check("T14", "Memor write 1", 1, r1.tick(pins(f, 1, 0, 0))); }
  // T15 Latchor set 44 (level 176): exact match only
  { const int in[5] = {172, 176, 180, 0, 255}, want[5] = {0, 176, 0, 0, 0};
    for (int i = 0; i < 5; ++i) { Rig r(&s, kLatchor, makeState(44, f)); const int o = r.tick(pins(f, in[i], 0, 0));
      s.check("T15", S("Latchor set 44 in %lld", in[i]), want[i], o); s.check("T15", S("Latchor readout in %lld", in[i]), want[i], r.level()); }
    Rig r(&s, kLatchor, makeState(64, f)); s.check("T15", "Latchor set 64 (level 255) in 255", 255, r.tick(pins(f, 255, 0, 0))); }
  // T16 Countor wrap, ceiling 255 (RIGHT 0); output is last tick's count
  { const int n[5] = {1, 127, 128, 255, 256}, want[5] = {1, 127, 128, 255, 0};
    for (int i = 0; i < 5; ++i) { Rig r(&s, kCountor, makeState(0, f, 0));
      for (int k = 0; k < n[i]; ++k) { r.tick(pins(f, 255, 0, 0)); r.tick(pins(f, 0, 0, 0)); }
      const int o = r.tick(pins(f, 0, 0, 0));
      s.check("T16", S("Countor wrap, %lld steps", n[i]), want[i], o); s.check("T16", S("Countor readout, %lld steps", n[i]), want[i], r.level()); }
    Rig r(&s, kCountor, makeState(0, f, 0)); for (int k = 0; k < 5; ++k) { r.tick(pins(f, 255, 0, 0)); r.tick(pins(f, 0, 0, 0)); }
    r.tick(pins(f, 0, 255, 0)); s.check("T16", "Countor reset edge -> 0 (published next tick)", 0, r.tick(pins(f, 0, 0, 0))); }
  // T17 Countor clamp, ceiling 128
  { Rig r(&s, kCountor, makeState(0, f, 1)); for (int k = 0; k < 130; ++k) { r.tick(pins(f, 255, 0, 128)); r.tick(pins(f, 0, 0, 128)); }
    s.check("T17", "Countor clamp ceiling 128, 130 steps", 128, r.tick(pins(f, 0, 0, 128))); }
  // T18 Fusor Sum: min(255, back + left + right)
  { const int P[5][3] = {{128, 127, 0}, {128, 128, 0}, {255, 1, 0}, {128, 127, 1}, {100, 50, 25}};
    for (auto& p : P) { Rig r(&s, kFusorSum, makeState(0, f)); const int o = r.tick(pins(f, p[0], p[1], p[2]));
      const int want = std::min(255, p[0] + p[1] + p[2]);
      s.check("T18", S("Fusor Sum %lld+%lld+%lld", p[0], p[1], p[2]), want, o); s.check("T18", S("Fusor Sum readout %lld+%lld+%lld", p[0], p[1], p[2]), want, r.level()); } }
  // T19 Edgeor rising: arm on the edge tick, 255 for exactly one tick on the next
  { Rig r(&s, kEdgeor, makeState(0, f, 0)); const int in[6] = {0, 0, 128, 128, 128, 0}, want[6] = {0, 0, 0, 255, 0, 0};
    for (int t = 0; t < 6; ++t) s.check("T19", S("Edgeor rising tick %lld (in %lld)", t, in[t]), want[t], r.tick(pins(f, in[t], 0, 0)));
    Rig rf(&s, kEdgeor, makeState(0, f, 1)); const int inf[4] = {128, 0, 0, 0}, wf[4] = {0, 0, 255, 0};
    for (int t = 0; t < 4; ++t) s.check("T19", S("Edgeor falling tick %lld (in %lld)", t, inf[t]), wf[t], rf.tick(pins(f, inf[t], 0, 0))); }
  // T20 Repeator, delay setting 2 (4 ticks): any input > 0 -> 255 after 4 ticks
  for (int v : {1, 127, 255}) { Rig r(&s, kRepeator, repeator::encode(0, f, 1, false)); int o[6];
    for (int t = 0; t < 6; ++t) o[t] = r.tick(pins(f, v, 0, 0));
    s.check("T20", S("Repeator in %lld, tick 3 (before delay)", v), 0, o[2]); s.check("T20", S("Repeator in %lld, tick 4", v), 255, o[3]); s.check("T20", S("Repeator in %lld, tick 6", v), 255, o[5]); }
  // T21 Randor range 128: each fresh clock edge rolls 1..128 and holds; readout shows N
  { Rig r(&s, kRandor, makeState(0, f)); int bad = 0, held = 0;
    for (int e = 0; e < 40; ++e) { ComponentInputs in = pins(f, 128, 255, 0); in.rng = 0x51ED5EEDull + uint64_t(e) * 7919ull; const int o = r.tick(in);
      bad += (o < 1 || o > 128); ComponentInputs lo = pins(f, 128, 0, 0); lo.rng = in.rng + 1; held += (r.tick(lo) != o); }
    s.check("T21", "Randor N=128: rolls outside 1..128 (of 40)", 0, bad); s.check("T21", "Randor: value changed while clock low (of 40)", 0, held);
    s.check("T21", "Randor readout shows N", 128, r.level()); }
  // T22 Breakor (setting 32 = trips above level 128): 128 passes, 129 trips and stays tripped
  { Rig r(&s, kFusor, makeState(32, f));
    s.check("T22", "Breakor in 128 passes", 128, r.tick(pins(f, 128, 0, 0)));
    s.check("T22", "Breakor in 129 trips -> 0", 0, r.tick(pins(f, 129, 0, 0)));
    s.check("T22", "Breakor stays tripped at 128", 0, r.tick(pins(f, 128, 0, 0)));
    Rig r0(&s, kFusor, makeState(0, f)); s.check("T22", "Breakor setting 0 = 255 max, in 255 passes", 255, r0.tick(pins(f, 255, 0, 0))); }
}
}  // namespace

int runTraceEval() {
  std::printf("LithoKraft 8-bit Trace eval T01-T22 (Mr Data 2026-12-14)\n");
  std::printf("LK_SIGNAL_U8=%d kMaxSignal=%d threads=1 (single-threaded harness)", int(kSignalU8), int(kMaxSignal));
#ifdef LK_DEBUGOPT
  std::printf(" build=DebugOpt");
#elif defined(NDEBUG)
  std::printf(" build=Release");
#else
  std::printf(" build=Debug");
#endif
  std::printf("\n");
  Suite a, b; runAll(a); runAll(b);
  const bool det = a.hash == b.hash && a.rows.size() == b.rows.size();
  int pass = 0, fail = 0;
  for (size_t i = 0; i < a.rows.size(); ++i) {
    const Rec& r = a.rows[i]; const bool ok = r.want == r.got;
    ok ? ++pass : ++fail;
    std::printf("  [%s] %s %s | want %lld got %lld\n", ok ? "PASS" : "FAIL", r.id.c_str(), r.what.c_str(), r.want, r.got);
  }
  std::printf("  [PENDING] T09 NOT part: no NOT component in the catalog; Seven/engineers add it (JD 2026-12-14), scored PENDING\n");
  std::printf("TRACE EVAL: rows %d pass %d fail %d | determinism %s (hash %016llx / %016llx)\n", int(a.rows.size()), pass, fail,
              det ? "MATCH" : "MISMATCH", (unsigned long long)a.hash, (unsigned long long)b.hash);
  return fail + (det ? 0 : 1000);
}
}  // namespace lithokraft
