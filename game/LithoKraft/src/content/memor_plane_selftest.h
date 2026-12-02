// 8-bit Trace (LK_SIGNAL_U8) stage 4: the Memor keeps its stored level in component memory (the copy the sim
// uses) and publishes a copy to its plane byte. This checks the two copies agree after a settle, and again after
// an import (the plane copy is re-derived from memory). Header-only; signal_selftest.cpp calls
// runMemorPlaneSelfTest() once. Flag off there is no plane copy, so it only reports a skip. Written 2026-12-02,
// not yet run (no link).
#pragma once
#include <cstdio>
#include <memory>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_range.h"

namespace lithokraft {

inline int runMemorPlaneSelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  if constexpr (!kSignalU8) {
    std::printf("  [SKIP] MEMOR PLANE: flag off, the Memor has no plane copy\n");
    return fails;
  }
  constexpr int wy = 20, z = 8, mx = 6;
  ChunkMap w;
  w.setRegistry(&blockRegistry());
  { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w.insert(std::move(col)); }
  for (int x = 0; x < 16; ++x) for (int zz = 0; zz < 16; ++zz) w.set(x, wy - 1, zz, kWaferSilicon);
  w.set(3, wy, z, kSwitch);
  w.set(4, wy, z, kRedTrace);
  w.set(5, wy, z, kRedTrace);
  w.set(mx, wy, z, kMemor); w.setState(mx, wy, z, makeState(0, 1));  // faces E: back = the Trace at x = 5
  cSignalSim sim;
  sim.scan(w);
  const cSignalSim::DirtyFn none = [](int, int, int) {};
  sim.use(w, 3, wy, z, none);  // Switch on: the Trace carries a level the Memor stores
  for (int i = 0; i < 40; ++i) sim.tick(w, 0, 0, 100, none);
  const ComponentMemory* m = sim.debugMem(mx, wy, z);
  check(m && m->history > 0 && int(w.getSignal(mx, wy, z)) == int(m->history),
        "MEMOR PLANE: after the settle the plane copy equals the memory copy, and it holds a level");
  // Import: wipe the plane copy, re-import the saved state, tick once: the plane copy is re-derived from memory.
  const auto saved = sim.exportState();
  w.setSignal(mx, wy, z, 0);
  bool imported = !saved.empty();
  for (const auto& [col, bytes] : saved) imported = sim.importState(bytes) && imported;
  sim.tick(w, 0, 0, 100, none);
  m = sim.debugMem(mx, wy, z);
  check(imported && m && m->history > 0 && int(w.getSignal(mx, wy, z)) == int(m->history),
        "MEMOR PLANE: after an import the plane copy is re-derived from the memory copy");
  return fails;
}

}  // namespace lithokraft