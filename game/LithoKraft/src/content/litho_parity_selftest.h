// 8-bit Trace (LK_SIGNAL_U8) stage 3: parity between the compiled lithography path (LithoIR chip) and the
// interpreter (live cSignalSim) on the same world. Header-only like signal_plane_selftest.h; signal_selftest.cpp
// calls runLithoParitySelfTest() once. With the flag on the chip path is switched off until LithoIR is routed
// through the plane, so the test checks that it compiles nothing and reports the parity part as skipped; once
// the chip is converted, drop the skip and it runs in both builds. Written 2026-12-02, not yet run (no link).
#pragma once
#include <cstdio>
#include <memory>
#include <vector>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_range.h"

namespace lithokraft {

inline int runLithoParitySelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  // One row at y = 20 on a wafer floor, west to east: Switch, Trace x2, Repeator (E), Trace x2, Repeator (E),
  // Trace, Memor (E, back = the Trace). Two identical worlds: A runs live, B runs the same ticks on the chip.
  constexpr int wy = 20, z = 8;
  struct Cell { int x; BlockId b; int facing; };
  const std::vector<Cell> row = {{3, kSwitch, 1},   {4, kRedTrace, 0}, {5, kRedTrace, 0}, {6, kRepeator, 1}, {7, kRedTrace, 0},
                                 {8, kRedTrace, 0}, {9, kRepeator, 1}, {10, kRedTrace, 0}, {11, kMemor, 1}};
  auto build = [&](ChunkMap& w) {
    w.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w.insert(std::move(col)); }
    for (int x = 0; x < 16; ++x) for (int zz = 0; zz < 16; ++zz) w.set(x, wy - 1, zz, kWaferSilicon);
    for (const Cell& c : row) { w.set(c.x, wy, z, c.b); if (c.facing) w.setState(c.x, wy, z, makeState(0, c.facing)); }
  };
  const cSignalSim::DirtyFn none = [](int, int, int) {};
  constexpr int kTicks = 40;  // long enough for both Repeators and the Memor to settle (steady-state compare)
  ChunkMap wa, wb;
  build(wa); build(wb);
  cSignalSim a, b;
  a.scan(wa); b.scan(wb);
  a.use(wa, 3, wy, z, none); b.use(wb, 3, wy, z, none);  // Switch on in both worlds
  for (int i = 0; i < kTicks; ++i) a.tick(wa, 0, 0, 100, none);
  b.tick(wb, 0, 0, 100, none);  // one live tick builds the nets the compiler reads
  cSignalSim::LithoStats st;
  const bool compiled = b.lithoCompile(wb, 0, wy - 1, 0, 15, wy + 1, 15, &st);
  if constexpr (kSignalU8) {
    check(!compiled && !b.lithoActive(), "LITHO PARITY (flag on): the chip path is off and compiles nothing; the interpreter keeps the circuit");
    std::printf("  [SKIP] LITHO PARITY: chip vs interpreter comparison waits for LithoIR to be routed through the 8-bit plane\n");
    return fails;
  }
  check(compiled && b.lithoActive() && st.nodes >= 3, "LITHO PARITY: the test row compiles to a chip (Repeators + Memor)");
  if (!compiled) return fails;
  const int ran = b.lithoRun(kTicks - 1);
  check(ran == kTicks - 1, "LITHO PARITY: the chip runs the remaining ticks without being invalidated");
  b.lithoWriteBack(wb, none);
  b.lithoCommit();
  bool same = true;
  for (const Cell& c : row) {
    if (c.b == kRedTrace || c.b == kSwitch) continue;  // wires are links on the chip, not nodes
    const ComponentMemory* ma = a.debugMem(c.x, wy, z);
    const ComponentMemory* mb = b.debugMem(c.x, wy, z);
    const bool cellSame = wa.getState(c.x, wy, z) == wb.getState(c.x, wy, z) && ma && mb && ma->out == mb->out && ma->out2 == mb->out2;
    if (!cellSame)
      std::printf("  [info] LITHO PARITY: x=%d state live 0x%04x chip 0x%04x out live %d chip %d\n", c.x, unsigned(wa.getState(c.x, wy, z)),
                  unsigned(wb.getState(c.x, wy, z)), ma ? int(ma->out) : -1, mb ? int(mb->out) : -1);
    same = same && cellSame;
  }
  check(same, "LITHO PARITY: after the same ticks every component's state and outputs match between the chip and the interpreter");
  return fails;
}

}  // namespace lithokraft