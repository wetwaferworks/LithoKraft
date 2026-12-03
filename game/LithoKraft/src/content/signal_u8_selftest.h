// 8-bit Trace upgrade (LK_SIGNAL_U8) test harness (Mr Data, 2026-12-02; rules sheet section h and
// Herominde's fair-play checklist). Header-only so this lane does not collide with edits to
// signal_selftest.cpp: that file includes this header and calls runSignalU8SelfTest() once.
// Tests that need the uint8 signal plane (Douglas) or the SGNL v4 loader print
// "[SKIP] SKIP-until-plane: ..." lines; those count as neither pass nor fail.
// Runs in both switch states. Goldens are not re-pinned here (only after tests 1-5 pass).
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/component.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // lkWireStrength: the plane (on) or the state bits (off)
#include "lithokraft/content/signal_range.h"
#include "lithokraft/content/signal_world.h"
#include "litholattice/sim/timing_handshake.h"
#include "components/bitor.h"
#include "components/pin_bands.h"

namespace lithokraft {
namespace u8test {

/// Reference old -> new strength map for SGNL v4 (JD 1:12 PM ET 2026-12-02: x4, saturate at 255).
/// Douglas's loader owns the real migration; this pins the rule the remap test compares against.
constexpr int remapV3ToV4(int old) {
  const int v = old < 0 ? 0 : old;
  return v * 4 > 255 ? 255 : v * 4;
}

struct Hasher {
  uint64_t h = 1469598103934665603ull;
  void mix(uint64_t v) { h ^= v; h *= 1099511628211ull; }
};

inline int eastFacing() {
  for (int d = 0; d < 4; ++d)
    if (kDirX[d] == 1) return d;
  return 1;
}

/// Run `ticks` world ticks on a fresh world from `build`, with the handshake authority at `workers`,
/// calling `drive(world, sim, t)` before each tick; return `hash(world, sim)`.
template <class Build, class Drive, class Hash>
uint64_t runWithWorkers(int workers, Build build, Drive drive, Hash hash, int ticks, int radius) {
  ChunkMap w = build();
  cSignalWorldSim ws;
  ws.scan(w);
  litholattice::cTimingHandshakeAuthority::Config hc;
  hc.workerThreads = unsigned(workers);
  litholattice::cTimingHandshakeAuthority authority(hc);
  ws.registerHandshake(authority);
  authority.start();
  const cSignalSim::DirtyFn none = [](int, int, int) {};
  auto& sim = ws.signal();
  for (int t = 0; t < ticks; ++t) {
    drive(w, sim, t);
    ws.tick(w, TickArea{0, 0, radius}, none);
  }
  const uint64_t h = hash(w, sim);
  authority.stop();
  return h;
}

}  // namespace u8test

inline int runSignalU8SelfTest() {
  using namespace litholattice;
  using namespace lithokraft::components;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  auto skip = [](const char* what) { std::printf("  [SKIP] SKIP-until-plane: %s\n", what); };
  char msg[1024];
  std::printf("  [info] U8: LK_SIGNAL_U8=%d kMaxSignal=%d decay/block=%d\n", int(LK_SIGNAL_U8), kMaxSignal,
              kSignalDecayPerBlock);
  const int counts[5] = {1, 2, 4, 8, 12};

  {  // 1. Band tables at 64 and 255 against the literal bands of the rules sheet (section e).
    bool ok = true;
    for (int v = 0; v <= 64; ++v) {
      const int ifor = v == 0 ? 7 : v <= 10 ? 0 : v <= 21 ? 1 : v <= 32 ? 2 : v <= 43 ? 3 : v <= 53 ? 4 : 5;
      const int via = v == 0 ? -1 : v < 22 ? 0 : v < 43 ? 1 : 2;
      const int bit = v < 16 ? 0 : v < 32 ? 1 : v < 48 ? 2 : 3;
      ok = ok && pin64::kIfor[size_t(v)] == ifor && pin64::kVia[size_t(v)] == via && pin64::kBitor[size_t(v)] == bit &&
           pin64::kCeil[size_t(v)] == (v == 0 ? 64 : v);
    }
    for (int v = 0; v <= 255; ++v) {
      const int ifor = v == 0 ? 7 : v <= 42 ? 0 : v <= 85 ? 1 : v <= 127 ? 2 : v <= 170 ? 3 : v <= 212 ? 4 : 5;
      const int via = v == 0 ? -1 : v <= 85 ? 0 : v <= 170 ? 1 : 2;
      ok = ok && pin255::kIfor[size_t(v)] == ifor && pin255::kVia[size_t(v)] == via &&
           pin255::kBitor[size_t(v)] == (v >> 6) && pin255::kCeil[size_t(v)] == (v == 0 ? 255 : v);
    }
    // Live Bitor at the compiled range: op select and NOR mask equal the literal rule, saturating.
    const int q = (kMaxSignal + 1) / 4, mask = kMaxSignal >= 128 ? 0xff : 0x7f;
    for (int c = -3; c <= kMaxSignal + 5; ++c) {
      const int cc = std::clamp(c, 0, kMaxSignal);
      ok = ok && bitorOpFor(c) == std::min(cc / q, 3);
    }
    for (int a = 0; a <= kMaxSignal; a += 3)
      for (int b = 0; b <= kMaxSignal; b += 5)
        ok = ok && bitorApply(3, a, b) == std::min((~(a | b)) & mask, kMaxSignal) &&
             bitorApply(1, a, b) == std::min(a | b, kMaxSignal);
    check(ok, "U8 BANDS: If-Or / Routor Via / Countor / Bitor tables pinned at 64 (shipped) and 255 (x4 even); live Bitor op + NOR mask follow kMaxSignal");
  }

  {  // 2. Remap rule (x4 sat 255) and what it changes, for JD to judge (rules sheet section d).
    bool ok = u8test::remapV3ToV4(0) == 0 && u8test::remapV3ToV4(1) == 4 && u8test::remapV3ToV4(32) == 128 &&
              u8test::remapV3ToV4(63) == 252 && u8test::remapV3ToV4(64) == 255 && u8test::remapV3ToV4(-1) == 0 &&
              u8test::remapV3ToV4(100) == 255;
    for (int v = 0; v < 64; ++v) ok = ok && u8test::remapV3ToV4(v + 1) > u8test::remapV3ToV4(v);
    check(ok, "U8 REMAP RULE: old strength x4 saturating at 255 (0->0, 1->4, 63->252, 64->255, never wraps, strictly monotone on 0..64)");
    std::string ifor, via, bit, ceil;
    for (int v = 0; v <= 64; ++v) {
      const size_t n = size_t(u8test::remapV3ToV4(v));
      if (pin64::kIfor[size_t(v)] != pin255::kIfor[n]) ifor += std::to_string(v) + " ";
      if (pin64::kVia[size_t(v)] != pin255::kVia[n]) via += std::to_string(v) + " ";
      if (pin64::kBitor[size_t(v)] != pin255::kBitor[n]) bit += std::to_string(v) + " ";
      if (u8test::remapV3ToV4(pin64::kCeil[size_t(v)]) != pin255::kCeil[n]) ceil += std::to_string(v) + " ";
    }
    std::printf("  [info] U8 REMAP CHANGES (old 0..64 values whose band moves after x4): If-Or {%s} Routor Via {%s} Bitor {%s} Countor ceiling {%s}\n",
                ifor.c_str(), via.c_str(), bit.c_str(), ceil.c_str());
    std::printf("  [info] U8 REMAP CHANGES (behaviour): decay stays 1/block, so an old 64 source (now 255) reaches 255 blocks, not 64: "
                "any build that relied on a wire dying out after 64 blocks lights farther; Comparator-style subtract chains see x4 values\n");
    skip("U8 REMAP: a v3 world loaded through SGNL v4 (x4 sat 255) vs the same world at 64, compared on the projected world, hash at 1/2/4/8/12 (needs the uint8 plane + migrateSignalV3ToV4)");
  }

  {  // 3. Overflow / saturation, every component (Herominde 1-2): drive 254, 255, 256, 1000 and 0-1 into
     //    every input a component reads; out / out2 / emitToward must stay in [0, kMaxSignal], never wrap.
    const cBehaviorCatalog& cat = cBehaviorCatalog::get();
    const int drives[] = {254, 255, 256, 1000, -1, kMaxSignal, kMaxSignal + 1};
    std::string bad;
    int tested = 0;
    for (size_t bi = 0; bi < blockRegistry().size(); ++bi) {
      const BlockId b = BlockId(bi);
      const cCompBehavior* c = cat.component(b);
      if (!c) continue;
      ++tested;
      bool okc = true;
      for (int f = 0; f < 4 && okc; ++f)
        for (int dv : drives) {
          ComponentInputs in;
          for (int s = 0; s < 4; ++s) { in.side[size_t(s)] = dv; in.level[size_t(s)] = dv < 0 ? -1 : dv; }
          in.top = dv;
          in.radioIn = dv;
          in.pushVert = dv;
          in.bottomVia = dv;
          in.bottomViaValid = true;
          ComponentMemory m{};
          CellState st = makeState(0, f);
          for (int t = 0; t < 8; ++t) {
            const ComponentStep k = c->tick(in, st, m);
            if (k.out < 0 || k.out > kMaxSignal || k.out2 < 0 || k.out2 > kMaxSignal) okc = false;
            m.out = uint8_t(std::clamp(k.out, 0, 255));
            m.out2 = uint8_t(std::clamp(k.out2, 0, 255));
            st = k.state;
            for (int d = 0; d < 4; ++d) {
              const int e = c->emitToward(d, st, m);
              if (e < 0 || e > kMaxSignal) okc = false;
            }
          }
          if (!okc) break;
        }
      if (!okc) bad += std::string(blockRegistry().def(b).name) + " ";
    }
    std::snprintf(msg, sizeof msg,
                  "U8 OVERFLOW: %d component blocks driven with 254/255/256/1000/-1 on every input stay in [0, %d] on out / out2 / emitToward (offenders: {%s})",
                  tested, kMaxSignal, bad.c_str());
    // 2026-12-03 (JD 3:45 PM): checked on the 8-bit build only. Flag off, a few components pass an over-range input
    // straight through (the off path relies on the sim clamping upstream); JD left the flag-off path alone.
    if constexpr (kSignalU8) check(bad.empty() && tested > 0, msg);
    else std::printf("  [SKIP] %s -- flag off: not checked (JD 2026-12-03 3:45 PM, flag-off clamp left alone; checked on the 8-bit build)\n", msg);
    skip("U8 OVERFLOW (plane): 255+1 and 0-1 on a live wire in the uint8 plane saturate at 255 / 0; SGNL bytes > 255 or garbage load clamped (Herominde 1, 3)");
  }

  {  // 4. Strength storage: CellState bits 0-6 hold the full range only on the OFF path.
    bool ok = true;
    for (int v = 0; v <= kMaxSignal; ++v) ok = ok && stValue(makeState(v, 1)) == v;
    if (kSignalU8)
      skip("U8 STORE: wire / component strength 0..255 round-trips (CellState bits 0-6 cap at 127; needs the uint8 plane)");
    else
      check(ok, "U8 STORE: strengths 0..kMaxSignal (64) round-trip through CellState bits 0-6 on the OFF path");
  }

  {  // 5. Hash identity at 1/2/4/8/12 (both switch states): a Switch driving a 100-Trace run (past 64).
    const int y = 8, east = u8test::eastFacing();
    auto build = [&]() {
      ChunkMap w;
      w.setRegistry(&blockRegistry());
      for (int cx = 0; cx < 7; ++cx) {
        auto col = std::make_unique<ChunkColumn>();
        col->cx = cx;
        col->cz = 0;
        w.insert(std::move(col));
      }
      for (int x = 0; x < 112; ++x) w.set(x, y - 1, 2, kWaferSilicon);
      w.set(0, y, 2, kSwitch);
      w.setState(0, y, 2, withAttach(makeState(0, east), 1));
      for (int x = 1; x <= 100; ++x) w.set(x, y, 2, kRedTrace);
      return w;
    };
    const cSignalSim::DirtyFn none = [](int, int, int) {};
    auto drive = [&](ChunkMap& w, cSignalSim& s, int t) {
      if (t == 2 || t == 60 || t == 90) s.use(w, 0, y, 2, none);
    };
    int v1 = -1, v64 = -1, v65 = -1, v100 = -1;
    auto hash = [&](ChunkMap& w, cSignalSim&) {
      u8test::Hasher h;
      for (int x = 0; x < 112; ++x)
        for (int yy = y - 1; yy <= y; ++yy) {
          h.mix(uint64_t(w.get(x, yy, 2))); h.mix(uint64_t(w.getState(x, yy, 2)));
          if constexpr (kSignalU8) h.mix(uint64_t(w.getSignal(x, yy, 2)));  // flag on: wire strength lives in the plane, so it is part of the hash
        }
      v1 = lkWireStrength(w, 1, y, 2); v64 = lkWireStrength(w, 64, y, 2);  // flag on: plane bytes (255 scale); off: state bits, unchanged
      v65 = lkWireStrength(w, 65, y, 2); v100 = lkWireStrength(w, 100, y, 2);
      return h.h;
    };
    uint64_t hs[5]{};
    bool ok = true;
    for (int i = 0; i < 5; ++i) {
      hs[i] = u8test::runWithWorkers(counts[i], build, drive, hash, 120, 8);
      ok = ok && hs[i] == hs[0];
    }
    std::snprintf(msg, sizeof msg,
                  "U8 HASH: Switch + 100-block Trace run, world hash identical at 1/2/4/8/12 handshake workers, LK_SIGNAL_U8=%d "
                  "(%016llx %016llx %016llx %016llx %016llx; strength at x=1/64/65/100: %d/%d/%d/%d)",
                  int(LK_SIGNAL_U8), (unsigned long long)hs[0], (unsigned long long)hs[1], (unsigned long long)hs[2],
                  (unsigned long long)hs[3], (unsigned long long)hs[4], v1, v64, v65, v100);
    std::printf("  [info] %s\n", msg);
    check(ok && hs[0] != 0, msg);
  }

  {  // 6. Sim-edge identity (Herominde 4): a wire crossing the simulated edge holds deterministically.
     //    A: chunk 1 loaded but outside the ticking radius (radius 0 around chunk 0).
     //    B: chunk 1 not loaded at all; the wire ends at the seam (x = 15) against a missing column.
    const int y = 8, east = u8test::eastFacing();
    const cSignalSim::DirtyFn none = [](int, int, int) {};
    auto makeBuild = [&](bool loadSecond) {
      return [=]() {
        ChunkMap w;
        w.setRegistry(&blockRegistry());
        for (int cx = 0; cx < (loadSecond ? 2 : 1); ++cx) {
          auto col = std::make_unique<ChunkColumn>();
          col->cx = cx;
          col->cz = 0;
          w.insert(std::move(col));
        }
        const int xEnd = loadSecond ? 30 : 15;
        for (int x = 0; x <= xEnd; ++x) w.set(x, y - 1, 2, kWaferSilicon);
        w.set(2, y, 2, kSwitch);
        w.setState(2, y, 2, withAttach(makeState(0, east), 1));
        for (int x = 3; x <= xEnd; ++x) w.set(x, y, 2, kRedTrace);
        return w;
      };
    };
    auto drive = [&](ChunkMap& w, cSignalSim& s, int t) {
      if (t == 1 || t == 20 || t == 33) s.use(w, 2, y, 2, none);
    };
    int seam[3] = {-1, -1, -1};
    auto hash = [&](ChunkMap& w, cSignalSim&) {
      u8test::Hasher h;
      for (int x = 0; x < 32; ++x) {
        h.mix(uint64_t(w.get(x, y, 2))); h.mix(uint64_t(w.getState(x, y, 2)));
        if constexpr (kSignalU8) h.mix(uint64_t(w.getSignal(x, y, 2)));  // flag on: the plane is part of the seam hash
      }
      seam[0] = lkWireStrength(w, 15, y, 2); seam[1] = lkWireStrength(w, 16, y, 2); seam[2] = lkWireStrength(w, 17, y, 2);
      return h.h;
    };
    for (int variant = 0; variant < 2; ++variant) {
      const auto build = makeBuild(variant == 0);
      uint64_t first = 0;
      bool ok = true;
      for (int i = 0; i < 5; ++i)
        for (int rep = 0; rep < 2; ++rep) {
          const uint64_t h = u8test::runWithWorkers(counts[i], build, drive, hash, 48, 0);
          if (i == 0 && rep == 0) first = h;
          ok = ok && h == first;
        }
      std::snprintf(msg, sizeof msg,
                    "U8 SIM-EDGE %s: wire crossing the ticking edge, hash identical over 2 runs x 1/2/4/8/12 workers (%016llx; strength x=15/16/17: %d/%d/%d)",
                    variant == 0 ? "A (next chunk loaded, not ticking)" : "B (next chunk not loaded)",
                    (unsigned long long)first, seam[0], seam[1], seam[2]);
      check(ok && first != 0, msg);
    }
  }

  {  // 7. Sub-tick burst hammer (Herominde 7): 24 changes per tick on one network; final state identical
     //    at every worker count (guards update suppression and stuck-signal dupes).
    const int y = 8;
    const int vmax = kMaxSignal < 127 ? kMaxSignal : 127;  // CellState-stored Dialor values (plane pending)
    auto build = [&]() {
      ChunkMap w;
      w.setRegistry(&blockRegistry());
      auto col = std::make_unique<ChunkColumn>();
      col->cx = 0;
      col->cz = 0;
      w.insert(std::move(col));
      for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) w.set(x, y - 1, z, kWaferSilicon);
      w.set(7, y, 2, kDialor); w.setState(7, y, 2, makeState(0, 1));   // Countor step (back)
      w.set(8, y, 2, kCountor); w.setState(8, y, 2, makeState(0, 1));
      w.set(9, y, 2, kRedTrace);
      w.set(5, y, 5, kDialor); w.setState(5, y, 5, makeState(0, 1));   // Bitor control (back, west)
      w.set(6, y, 4, kDialor); w.setState(6, y, 4, makeState(0, 2));   // operand from the north, facing S
      w.set(6, y, 6, kDialor); w.setState(6, y, 6, makeState(0, 0));   // operand from the south, facing N
      w.set(6, y, 5, kBitor); w.setState(6, y, 5, makeState(0, 1));
      for (int x = 7; x < 14; ++x) w.set(x, y, 5, kRedTrace);
      return w;
    };
    uint32_t rng = 0;
    auto drive = [&](ChunkMap& w, cSignalSim& s, int t) {
      if (t == 0) rng = 0x8B17u;
      for (int k = 0; k < 24; ++k) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        static const int px[4] = {7, 5, 6, 6}, pz[4] = {2, 5, 4, 6}, pf[4] = {1, 1, 2, 0};
        const int i = int(rng & 3u), v = int((rng >> 8) % uint32_t(vmax + 1));
        w.setState(px[i], y, pz[i], makeState(i == 0 ? ((v & 1) ? 8 : 0) : v, pf[i]));
        s.onBlockChanged(px[i], y, pz[i], kDialor);
      }
    };
    auto hash = [&](ChunkMap& w, cSignalSim& s) {
      u8test::Hasher h;
      for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 8; ++z) { h.mix(uint64_t(w.get(x, y, z))); h.mix(uint64_t(w.getState(x, y, z))); }
      if (const ComponentMemory* m = s.debugMem(8, y, 2)) h.mix((uint64_t(m->out) << 16) | (uint64_t(m->prevIn) << 8) | m->prevSide);
      if (const ComponentMemory* m = s.debugMem(6, y, 5)) h.mix((uint64_t(m->out) << 16) | (uint64_t(m->prevClk) << 8) | m->timer);
      return h.h;
    };
    uint64_t hs[5]{};
    bool ok = true;
    for (int i = 0; i < 5; ++i) {
      hs[i] = u8test::runWithWorkers(counts[i], build, drive, hash, 64, 1);
      ok = ok && hs[i] == hs[0];
    }
    std::snprintf(msg, sizeof msg,
                  "U8 BURST: 24 Dialor changes per tick into a Countor + Bitor network for 64 ticks, final state identical at 1/2/4/8/12 workers "
                  "(%016llx %016llx %016llx %016llx %016llx)",
                  (unsigned long long)hs[0], (unsigned long long)hs[1], (unsigned long long)hs[2], (unsigned long long)hs[3],
                  (unsigned long long)hs[4]);
    std::printf("  [info] %s\n", msg);
    check(ok && hs[0] != 0, msg);
  }

  skip("U8 GOLDENS: new goldens per upgraded component (Bitor, Routor, If-Or, Countor, then Thresholdor, Catchors, Repeators, Vias); re-pin only after the plane tests pass");
  return fails;
}

}  // namespace lithokraft