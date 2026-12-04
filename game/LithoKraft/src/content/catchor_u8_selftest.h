// 8-bit Trace (LK_SIGNAL_U8): Catchor v2, the sample-and-hold register (JD go 2026-12-03 3:19 PM, rule A).
// Back = trigger, channel 1..255, rising edge of (back level == channel), a held pulse fires once. Left = data line, sampled on
// ticks 0..3 after the trigger (last value kept), passed to the front at tick 5 (6 ticks in all), held until the next write. A retrigger
// inside the 6-tick window is ignored. Unwired data reads the trigger level; wired but silent data writes 0 (unruled proposal).
// Part 1 drives the behaviour directly (no sim): edge, held pulse, window, latency, retrigger, data 0 / 255, legacy conversion, steps.
// Part 2 runs a small circuit through the sim (hold after the source is gone, SGNL / plane re-derive on import) and checks the
// world hash at 1 / 2 / 4 / 8 / 12 handshake workers. Header-only; signal_selftest.cpp calls runCatchorU8SelfTest() once. Flag off:
// the old Catchor is unchanged, so this only reports a skip. Written 2026-12-03, ClCompile-checked only (Mr Data links and runs).
#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/component.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"
#include "lithokraft/content/signal_range.h"
#include "lithokraft/content/signal_world.h"
#include "litholattice/sim/timing_handshake.h"

namespace lithokraft {

inline int runCatchorU8SelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  if constexpr (!kSignalU8) {
    std::printf("  [SKIP] CATCHOR U8: flag off, the old Catchor is unchanged\n");
    return fails;
  }
  const cCompBehavior* c = cBehaviorCatalog::get().component(kCatchor);
  check(c != nullptr, "CATCHOR U8: the behaviour is registered");
  if (!c) return fails;
  // Facing N: back = S (side 2, red trigger), left = W (side 3, data), front = N. aux 0 = wired, red.
  auto mkIn = [&](int back, int data, bool dataWired) {
    ComponentInputs in;
    in.ch[2] = 1; in.side[2] = back; in.side[3] = data; in.dataWired = dataWired;
    return in;
  };
  struct Reg {
    CellState st = makeState(0, 0, 0, false);
    ComponentMemory m;
    int tick(const cCompBehavior* c, const ComponentInputs& in) {
      const ComponentStep s = c->tick(in, st, m);
      st = s.state;
      m.out = uint8_t(s.out);
      return s.out;
    }
  };
  auto at = [&](int ch) { Reg r; r.m.channel = uint8_t(ch); r.m.beacon = true; return r; };
  constexpr int ch = 100;
  // --- rising edge once, 6-tick latency, held pulse fires once ---
  {
    Reg r = at(ch);
    std::vector<int> out;
    for (int t = 0; t < 40; ++t) out.push_back(r.tick(c, mkIn(t < 2 ? 0 : ch, 77, true)));  // trigger tick T = 2, back stays at the channel
    int first = -1; for (int t = 0; t < 40 && first < 0; ++t) if (out[size_t(t)] != 0) first = t;
    check(first == 2 + 5, "CATCHOR U8: the held value reaches the front 6 ticks in (tick T + 5, ages 0..5)");
    bool steady = first >= 0; for (int t = first; t < 40 && steady; ++t) steady = out[size_t(t)] == 77;
    check(steady, "CATCHOR U8: a held trigger fires ONCE: the front holds 77 for the rest of the run, no refire");
    for (int t = 0; t < 12; ++t) r.tick(c, mkIn(ch, 11 + t, true));  // data changes long after the window
    check(r.m.history == 77, "CATCHOR U8: data changes outside a write never touch the held value");
  }
  // --- exact match only ---
  {
    Reg r = at(ch); bool quiet = true;
    for (int t = 0; t < 12; ++t) quiet = quiet && r.tick(c, mkIn(t % 2 ? ch - 1 : ch + 1, 50, true)) == 0;
    check(quiet && r.m.timer == 0, "CATCHOR U8: rule A is exact: channel +/- 1 never triggers");
  }
  // --- 4-tick sample window keeps the last value read (tick 3) ---
  {
    Reg r = at(ch);
    r.tick(c, mkIn(0, 99, true));  // before the trigger: ignored
    int o = 0;
    for (int k = 0; k < 6; ++k) o = r.tick(c, mkIn(ch, 10 + k, true));  // ages 0..5: data 10..15
    check(o == 13 && r.m.history == 13, "CATCHOR U8: sample window = ages 0..3, the LAST value read (13) is kept; ages 4 and 5 are ignored");
  }
  // --- retrigger inside the window is ignored; a clean new edge after it writes ---
  {
    Reg r = at(ch);
    std::vector<int> out;
    auto go = [&](int back, int data) { out.push_back(r.tick(c, mkIn(back, data, true))); };
    go(ch, 21); go(0, 21); go(0, 21); go(ch, 21);   // age 0 trigger, back drops, new rising edge at age 3 (inside the window)
    go(ch, 55); go(ch, 55);                         // ages 4, 5: the value 21 is presented
    const int presented = out.back();
    for (int t = 0; t < 12; ++t) go(ch, 55);        // back stays: no further write
    bool kept = true; for (size_t i = 5; i < out.size(); ++i) kept = kept && out[i] == 21;
    check(presented == 21 && kept, "CATCHOR U8: a retrigger inside the 6-tick window is ignored (no second write, held stays 21)");
    go(0, 55); go(ch, 55);                          // a clean new edge after the window: sample window of 4 ticks, then 2 more
    int last = 0; for (int t = 0; t < 5; ++t) { go(ch, 55); last = out.back(); }
    check(last == 55, "CATCHOR U8: after the window a new edge writes again (55 reaches the front)");
  }
  // --- data 0 and 255; wired but silent data writes 0; unwired data reads the trigger level ---
  {
    Reg r = at(ch);
    for (int t = 0; t < 8; ++t) r.tick(c, mkIn(ch, 77, true));
    check(r.m.history == 77, "CATCHOR U8: setup: 77 held");
    for (int t = 0; t < 2; ++t) r.tick(c, mkIn(0, 0, true));
    for (int t = 0; t < 8; ++t) r.tick(c, mkIn(ch, 0, true));
    check(r.m.history == 0 && r.m.out == 0, "CATCHOR U8: a wired data line at 0 writes 0 (the front clears)");
    Reg q = at(ch);
    for (int t = 0; t < 8; ++t) q.tick(c, mkIn(ch, 255, true));
    check(q.m.history == 255 && q.m.out == 255, "CATCHOR U8: data 255 passes whole");
    Reg u = at(ch);
    for (int t = 0; t < 8; ++t) u.tick(c, mkIn(ch, 200, false));
    check(u.m.history == ch, "CATCHOR U8: an unwired data line reads the matched back level (the old pulse level)");
    Reg s = at(ch);
    for (int t = 0; t < 8; ++t) s.tick(c, mkIn(ch, 0, true));
    check(s.m.history == 0, "CATCHOR U8: wired but silent data writes 0 (UNRULED proposal, flagged to JD)");
  }
  // --- legacy conversion: channel = clamp(old setting x4, 1, 255), old 0 -> 1, on the first tick ---
  {
    const int want[][2] = {{0, 1}, {1, 4}, {25, 100}, {63, 252}, {64, 255}};
    bool ok = true;
    for (const auto& w : want) {
      Reg r; r.st = makeState(w[0], 0, 0, false);
      r.tick(c, mkIn(0, 0, false));
      ok = ok && r.m.beacon && int(r.m.channel) == w[1];
    }
    check(ok, "CATCHOR U8: old saves: channel = clamp(setting x4, 1, 255), old 0 becomes 1 (0 / 1 / 25 / 63 / 64 -> 1 / 4 / 100 / 252 / 255)");
    Reg r; r.st = makeState(25, 0, 0, false);
    const int miss = r.tick(c, mkIn(25, 5, false));  // 25 is not the channel (100)
    bool never = miss == 0; for (int t = 0; t < 8; ++t) never = never && r.tick(c, mkIn(25, 5, false)) == 0;
    Reg q; q.st = makeState(25, 0, 0, false);
    for (int t = 0; t < 8; ++t) q.tick(c, mkIn(100, 5, false));
    check(never && q.m.history == 100, "CATCHOR U8: an old setting 25 now triggers on level 100 and, with no data wired, holds the matched level");
  }
  // --- Use +16, Alt+Use +1, wrapping 1..255 (CloudAtlas defaults) ---
  {
    Reg r = at(250);
    r.st = *c->use(r.st, r.m);
    const int a = r.m.channel;
    Reg q = at(255);
    q.st = *c->useAlt(q.st, q.m);
    Reg f; f.st = makeState(0, 0, 0, false);  // fresh block: legacy channel 1
    f.st = *c->useAlt(f.st, f.m);
    check(a == 11 && q.m.channel == 1 && f.m.channel == 2 && f.m.beacon, "CATCHOR U8: Use +16 and Alt+Use +1 wrap within 1..255 (250 +16 -> 11, 255 +1 -> 1, fresh 1 +1 -> 2)");
  }
  // --- mid-window memory carries everything: a copy continues identically ---
  {
    Reg r = at(ch);
    for (int t = 0; t < 3; ++t) r.tick(c, mkIn(ch, 40 + t, true));
    Reg q = r;
    bool same = true;
    for (int t = 0; t < 8; ++t) same = same && r.tick(c, mkIn(ch, 90, true)) == q.tick(c, mkIn(ch, 90, true));
    check(same && r.m.history == q.m.history && r.m.history != 0, "CATCHOR U8: the window state lives wholly in component memory (a copied memory continues identically)");
  }
  // --- sim: switch -> Trace -> Catchor (data from a torch Trace) -> front Trace ---
  constexpr int wy = 20, z = 8;
  auto build = [&]() {
    ChunkMap w;
    w.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w.insert(std::move(col)); }
    for (int x = 0; x < 16; ++x) for (int zz = 0; zz < 16; ++zz) w.set(x, wy - 1, zz, kWaferSilicon);
    w.set(3, wy, z, kSwitch);
    for (int x = 4; x <= 7; ++x) w.set(x, wy, z, kRedTrace);   // back level at x = 7 is 252 (255, 254, 253, 252)
    w.set(8, wy, z, kCatchor); w.setState(8, wy, z, makeState(63, 1, 0, false));  // faces E, wired, old setting 63 -> channel 252
    w.set(9, wy, z, kRedTrace);                                 // front
    w.set(8, wy, z - 1, kRedTrace); w.set(8, wy, z - 2, kRedTorch);  // data line (left of an E-facing Catchor is N): 255
    return w;
  };
  const cSignalSim::DirtyFn none = [](int, int, int) {};
  {
    ChunkMap w = build();
    cSignalSim sim; sim.scan(w);
    sim.use(w, 3, wy, z, none);  // switch on
    for (int i = 0; i < 40; ++i) sim.tick(w, 0, 0, 100, none);
    const int backL = lkWireStrength(w, 7, wy, z);
    const ComponentMemory* m = sim.debugMem(8, wy, z);
    std::printf("  [info] catchor sim: back level %d, held %d, plane %d, front %d, channel %d\n", backL, m ? int(m->history) : -1,
                int(w.getSignal(8, wy, z)), lkWireStrength(w, 9, wy, z), m ? int(m->channel) : -1);
    check(backL == 252 && m && m->channel == 252 && m->history == 255, "CATCHOR U8 SIM: back 252 = channel 252 triggers and the data line (255) is held");
    check(int(w.getSignal(8, wy, z)) == 255 && lkWireStrength(w, 9, wy, z) > 0, "CATCHOR U8 SIM: the plane copy holds 255 and the front Trace is lit");
    sim.use(w, 3, wy, z, none);  // switch off: the trigger goes away
    for (int i = 0; i < 30; ++i) sim.tick(w, 0, 0, 100, none);
    m = sim.debugMem(8, wy, z);
    check(m && m->history == 255 && int(w.getSignal(8, wy, z)) == 255 && lkWireStrength(w, 9, wy, z) > 0,
          "CATCHOR U8 SIM: the front HOLDS the value after the source is gone, until the next completed write");
    const auto saved = sim.exportState();
    w.setSignal(8, wy, z, 0);
    bool imported = !saved.empty();
    for (const auto& [col, bytes] : saved) imported = sim.importState(bytes) && imported;
    sim.tick(w, 0, 0, 100, none);
    m = sim.debugMem(8, wy, z);
    check(imported && m && m->history == 255 && int(w.getSignal(8, wy, z)) == 255,
          "CATCHOR U8 SIM: after an SGNL import the held value is intact and the plane copy is re-derived from memory");
  }
  // --- data line "wired" = a neighbour whose output actually drives the data face (2026-12-04, JD ruling) ---
  auto emptyWorld = [&]() {
    ChunkMap w;
    w.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w.insert(std::move(col)); }
    for (int x = 0; x < 16; ++x) for (int zz = 0; zz < 16; ++zz) w.set(x, wy - 1, zz, kWaferSilicon);
    return w;
  };
  {
    // Packed row, pitch 1: six Catchors side by side facing N, each one's left (data) neighbour is the previous Catchor, whose
    // output faces N, AWAY from it. Each has its own torch-fed Trace behind it (level 255 = channel 255, old setting 64). No column
    // may read the neighbour as a silent data line: all six unwired -> the matched back level (255) is held in every column.
    ChunkMap w = emptyWorld();
    constexpr int x0 = 2, n = 6, rz = 8;
    for (int i = 0; i < n; ++i) {
      w.set(x0 + i, wy, rz, kCatchor); w.setState(x0 + i, wy, rz, makeState(64, 0, 0, false));
      w.set(x0 + i, wy, rz + 1, kRedTrace);
      w.set(x0 + i, wy, rz + 2, kRedTorch);
    }
    cSignalSim sim; sim.scan(w);
    for (int i = 0; i < 40; ++i) sim.tick(w, 0, 0, 100, none);
    bool every = true; int bad = -1, cols = 0;
    for (int i = 0; i < n; ++i) {
      const ComponentMemory* m = sim.debugMem(x0 + i, wy, rz);
      const bool ok = m && m->channel == 255 && m->history == 255 && int(w.getSignal(x0 + i, wy, rz)) == 255;
      every = every && ok; if (ok) ++cols; else if (bad < 0) bad = i;
    }
    std::printf("  [info] catchor packed row pitch 1: %d of %d columns hold 255, first bad column %d\n", cols, n, bad);
    check(every, "CATCHOR U8 PACKED ROW: pitch 1, each left neighbour faces away (not a data line): every column fires and holds the matched level");
  }
  for (int variant = 0; variant < 3; ++variant) {
    // Same back chain as above (channel 252). The data side (N of the E-facing Catchor): 0 = a real driver, silent (a Catchor facing
    // S, drives the face); 1 = a real driver at a level (Trace fed by a torch, 255); 2 = nothing (unwired, reads the matched level 252).
    ChunkMap w = build();
    w.set(8, wy, z - 1, kAir); w.set(8, wy, z - 2, kAir);
    if (variant == 0) { w.set(8, wy, z - 1, kCatchor); w.setState(8, wy, z - 1, makeState(0, 2, 0, false)); }
    if (variant == 1) { w.set(8, wy, z - 1, kRedTrace); w.set(8, wy, z - 2, kRedTorch); }
    cSignalSim sim; sim.scan(w);
    sim.use(w, 3, wy, z, none);
    for (int i = 0; i < 40; ++i) sim.tick(w, 0, 0, 100, none);
    const ComponentMemory* m = sim.debugMem(8, wy, z);
    const int want = variant == 0 ? 0 : variant == 1 ? 255 : 252;
    char msg[160];
    std::snprintf(msg, sizeof msg, "CATCHOR U8 DATA FACE: %s -> the Catchor fires (back matched) and holds %d",
                  variant == 0 ? "a real driver, silent, writes 0" : variant == 1 ? "a real driver at 255 is written" : "no neighbour: unwired reads the matched back level", want);
    check(m && m->prevIn == 1 && m->history == want && int(w.getSignal(8, wy, z)) == want, msg);
  }
  // --- determinism: world hash identical at 1 / 2 / 4 / 8 / 12 handshake workers ---
  {
    auto hashOf = [&](ChunkMap& w, cSignalSim& s) {
      uint64_t h = 1469598103934665603ull;
      auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
      for (int x = 0; x < 16; ++x) for (int zz = 0; zz < 16; ++zz) for (int y = wy - 1; y <= wy; ++y) {
        mix(uint64_t(w.get(x, y, zz))); mix(uint64_t(w.getState(x, y, zz))); mix(uint64_t(w.getSignal(x, y, zz)));
      }
      if (const ComponentMemory* m = s.debugMem(8, wy, z))
        mix(uint64_t(m->out) | (uint64_t(m->prevIn) << 8) | (uint64_t(m->prevSide) << 16) | (uint64_t(m->history) << 24) | (uint64_t(m->timer) << 32) | (uint64_t(m->channel) << 40));
      return h;
    };
    auto runWorkers = [&](int workers) {
      ChunkMap w = build();
      cSignalWorldSim ws; ws.scan(w);
      cTimingHandshakeAuthority::Config hc; hc.workerThreads = unsigned(workers);
      cTimingHandshakeAuthority authority(hc);
      ws.registerHandshake(authority);
      authority.start();
      auto& sim = ws.signal();
      for (int t = 0; t < 120; ++t) {
        if (t % 12 == 0) sim.use(w, 3, wy, z, none);                   // trigger edges, some inside an open window
        if (t % 30 == 7) { w.set(8, wy, z - 2, (t / 30) % 2 ? kAir : kRedTorch); sim.onBlockChanged(8, wy, z - 2, w.get(8, wy, z - 2)); }  // data changes
        ws.tick(w, TickArea{0, 0, 4}, none);
      }
      const uint64_t h = hashOf(w, sim);
      authority.stop();
      return h;
    };
    const int counts[] = {1, 2, 4, 8, 12};
    uint64_t hs[5]{};
    bool ok = true;
    for (int i = 0; i < 5; ++i) { hs[i] = runWorkers(counts[i]); if (i > 0) ok = ok && hs[i] == hs[0]; }
    char msg[256];
    std::snprintf(msg, sizeof msg, "CATCHOR U8 HASH: world + Catchor memory hash identical at 1/2/4/8/12 handshake workers (%016llx %016llx %016llx %016llx %016llx)",
                  (unsigned long long)hs[0], (unsigned long long)hs[1], (unsigned long long)hs[2], (unsigned long long)hs[3], (unsigned long long)hs[4]);
    check(ok && hs[0] != 0, msg);
  }
  return fails;
}

}  // namespace lithokraft
