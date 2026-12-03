// 8-bit Trace upgrade (LK_SIGNAL_U8): tests for the uint8 signal plane, the x4 saturating strength conversion,
// the role-aware SGNL v3 -> v4 memory migration and the Pulsor relay flag. Header-only like signal_u8_selftest.h:
// signal_selftest.cpp includes it and calls runSignalPlaneSelfTest() once. Runs in both switch states; every
// check that depends on the switch says which side it covers. (2026-12-02)
#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/component.h"
#include "lithokraft/content/signal_plane.h"
#include "lithokraft/content/signal_range.h"
#include "lithokraft/content/signal_sat_u8.h"

namespace lithokraft {

inline int runSignalPlaneSelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  std::printf("  [info] PLANE: LK_SIGNAL_U8=%d kMaxSignal=%d\n", int(LK_SIGNAL_U8), kMaxSignal);

  {  // 1. x4 saturating conversion, edge cases and the whole byte range against the reference.
    bool ok = lkStrengthV3ToV4(0) == 0 && lkStrengthV3ToV4(1) == 4 && lkStrengthV3ToV4(32) == 128 &&
              lkStrengthV3ToV4(63) == 252 && lkStrengthV3ToV4(64) == 255 && lkStrengthV3ToV4(65) == 255 &&
              lkStrengthV3ToV4(255) == 255;
    for (int v = 0; v <= 255; ++v) ok = ok && lkStrengthV3ToV4(uint8_t(v)) == uint8_t(v * 4 > 255 ? 255 : v * 4);
    for (int v = 0; v < 64; ++v) ok = ok && lkStrengthV3ToV4(uint8_t(v + 1)) > lkStrengthV3ToV4(uint8_t(v));
    check(ok, "PLANE CONVERT: v3 -> v4 strength is x4 saturating at 255 (0/1/32/63/64/65/255 and every byte; strictly monotone on 0..64; never wraps)");
  }

  {  // 2. Plane storage in a ChunkMap: round trip 0..255, absent sub-chunk reads 0, overwrite, block replace clears it.
    ChunkMap w;
    w.setRegistry(&blockRegistry());
    auto col = std::make_unique<ChunkColumn>();
    col->cx = 0;
    col->cz = 0;
    w.insert(std::move(col));
    const int y = 8;
    bool ok = w.getSignal(3, y, 4) == 0;  // no sub-chunk yet
    w.setSignal(3, y, 4, 200);
    ok = ok && w.getSignal(3, y, 4) == 0;  // still no sub-chunk: nothing allocated, nothing stored
    w.set(3, y, 4, kRedTrace);
    ok = ok && w.getSignal(3, y, 4) == 0;  // fresh cell
    for (int v = 0; v <= 255; ++v) {
      w.setSignal(3, y, 4, uint8_t(v));
      ok = ok && w.getSignal(3, y, 4) == v && w.getSignal(4, y, 4) == 0 && w.getSignal(3, y + 1, 4) == 0;
    }
    w.setSignal(3, y, 4, 77);
    w.set(3, y, 4, kRedTrace);  // block write on the cell: plane byte resets like the state word
    ok = ok && w.getSignal(3, y, 4) == 0;
    w.setSignal(3, y, 4, 9);
    ok = ok && w.getSignal(-1, y, 4) == 0 && w.getSignal(3, -1, 4) == 0 && w.getSignal(3, 100000, 4) == 0 && w.getSignal(3000, y, 4) == 0;
    check(ok, "PLANE STORE: uint8 plane round-trips 0..255 per cell, is isolated from neighbours, reads 0 when absent / out of range, resets on a block write");
    SubChunk a;
    a.setSignal(1, 2, 3, 5);
    SubChunk b = a;  // CoW / world snapshots copy SubChunk by value
    b.setSignal(1, 2, 3, 6);
    check(a.signalAt(1, 2, 3) == 5 && b.signalAt(1, 2, 3) == 6 && !a.setSignal(1, 2, 3, 5) && a.setSignal(1, 2, 3, 0),
          "PLANE STORE: a copied sub-chunk owns its own plane; setSignal reports whether the byte changed");
    SubChunk e;
    check(!e.setSignal(0, 0, 0, 0) && e.signal.empty() && e.signalAt(15, 15, 15) == 0,
          "PLANE STORE: writing 0 to an empty plane allocates nothing");
  }

  {  // 3. Accessors: off = CellState bits 0-6 with connection bits kept; on = the plane, cell state untouched.
    ChunkMap w;
    w.setRegistry(&blockRegistry());
    auto col = std::make_unique<ChunkColumn>();
    col->cx = 0;
    col->cz = 0;
    w.insert(std::move(col));
    const int y = 8;
    w.set(2, y, 2, kRedTrace);
    const CellState conn = CellState(0x1280);  // connection / attach bits above bit 6, value 0
    w.setState(2, y, 2, conn);
    bool ok = true;
    for (int v = 0; v <= kMaxSignal; ++v) {
      lkSetWireStrength(w, 2, y, 2, v);
      ok = ok && lkWireStrength(w, 2, y, 2) == v;
      if constexpr (kSignalU8) ok = ok && w.getState(2, y, 2) == conn;               // plane: state word untouched
      else ok = ok && (w.getState(2, y, 2) & CellState(~0x7F)) == conn && stValue(w.getState(2, y, 2)) == v;  // off: bits 7-15 kept
    }
    // 2026-12-03 (JD 3:45 PM): the out-of-range clamp is checked on the 8-bit build only. Flag off, lkSetWireStrength
    // writes bits 0-6 unclamped (-5 wraps); JD left the flag-off path alone, so the off build checks 0..64 only.
    if constexpr (kSignalU8) {
      lkSetWireStrength(w, 2, y, 2, -5);
      ok = ok && lkWireStrength(w, 2, y, 2) == 0;
      lkSetWireStrength(w, 2, y, 2, 300);
      ok = ok && lkWireStrength(w, 2, y, 2) == 255;
      lkSetWireStrength(w, 2, y, 2, 255);
      ok = ok && lkWireStrength(w, 2, y, 2) == 255;
      check(ok, "PLANE ACCESS: lkWireStrength / lkSetWireStrength follow the switch (off: bits 0-6, connection bits kept; on: plane 0..255, clamped, state word untouched)");
    } else {
      check(ok, "PLANE ACCESS (flag off): lkWireStrength / lkSetWireStrength use bits 0-6 for 0..64, connection bits kept");
      std::printf("  [SKIP] PLANE ACCESS clamp (flag off): -5 / 300 are not clamped on the 0..64 path; JD 2026-12-03 3:45 PM: flag-off left alone, the clamp is checked on the 8-bit build\n");
    }
  }

  {  // 4. Role-aware SGNL v3 -> v4 memory migration.
    const cBehaviorCatalog& cat = cBehaviorCatalog::get();
    ComponentMemory p;
    p.prevIn = 128 | 10; p.prevSide = 20; p.history = 5; p.timer = 3; p.prevClk = 7;
    lkMigrateMemoryV3ToV4(cat.component(kPulsor), p);
    check(p.prevIn == 40 && p.prevSide == 80 && p.history == 20 && p.beacon && p.timer == 3 && p.prevClk == 7,
          "PLANE MIGRATE: Pulsor v3 memory -> x4 on prevIn / prevSide / history, relay flag out of prevIn bit 7 into beacon, timer and clock untouched");
    ComponentMemory p2;
    p2.prevIn = 64; p2.prevSide = 99; p2.history = 64;  // a held 64; a junk pending value above 64 (the v3 behaviour ignored it)
    lkMigrateMemoryV3ToV4(cat.component(kPulsor), p2);
    check(p2.prevIn == 255 && p2.prevSide == 0 && p2.history == 255 && !p2.beacon,
          "PLANE MIGRATE: Pulsor 64 -> 255 saturating, out-of-range pending dropped (never becomes 255), no relay flag stays clear");
    ComponentMemory mm;
    mm.prevIn = 17; mm.prevSide = 1; mm.history = 9; mm.timer = 4;
    lkMigrateMemoryV3ToV4(cat.component(kMemor), mm);
    check(mm.prevIn == 68 && mm.prevSide == 4 && mm.history == 9 && mm.timer == 4,
          "PLANE MIGRATE: Memor last write / side scaled x4, other bytes untouched");
    ComponentMemory rp;
    rp.history = 0xA5; rp.timer = 0x5A; rp.historyHi = 0xBEEF; rp.prevIn = 0xC3; rp.prevSide = 0x3C; rp.prevClk = 0x81; rp.channel = 0;
    const ComponentMemory before = rp;
    lkMigrateMemoryV3ToV4(cat.component(kRepeator), rp);
    check(rp.history == before.history && rp.timer == before.timer && rp.historyHi == before.historyHi && rp.prevIn == before.prevIn &&
              rp.prevSide == before.prevSide && rp.prevClk == before.prevClk && rp.channel == before.channel && !rp.beacon,
          "PLANE MIGRATE: Repeator delay line (history, historyHi, prevIn / prevSide / prevClk / channel) is never rescaled");
    ComponentMemory bm;
    bm.prevIn = 10; bm.prevSide = 16; bm.prevClk = 63; bm.timer = 2;
    lkMigrateMemoryV3ToV4(cat.component(kBitor), bm);
    check(bm.prevIn == 40 && bm.prevSide == 64 && bm.prevClk == 252 && bm.timer == 2, "PLANE MIGRATE: Bitor west / east / control scaled, timer untouched");
    ComponentMemory cm;
    cm.prevIn = 5; cm.prevSide = 4; cm.prevClk = 3;
    lkMigrateMemoryV3ToV4(cat.component(kCountor), cm);
    check(cm.prevIn == 20 && cm.prevSide == 16 && cm.prevClk == 3, "PLANE MIGRATE: Countor counts scaled, step / reset edge bits untouched");
    ComponentMemory none;
    none.prevIn = 9;
    lkMigrateMemoryV3ToV4(nullptr, none);
    check(none.prevIn == 9, "PLANE MIGRATE: unknown component class (null behaviour) is left unchanged");
  }

  {  // 5. Pulsor relay mode under both switch states: arm on the edge, fire next tick, no refire; flag placement follows the switch.
    const cCompBehavior* pul = cBehaviorCatalog::get().component(kPulsor);
    bool ok = pul != nullptr;
    const int vals[] = {1, 10, 64, 100, 200, 255};
    for (int data : vals) {
      if (!ok || data > kMaxSignal) continue;
      const int f = 1;
      ComponentInputs in;
      in.side[size_t(dirBack(f))] = data;
      ComponentMemory m;
      CellState st = makeState(0, f);
      const ComponentStep armed = pul->tick(in, st, m);  // rising edge, no clock: armed, no output yet
      ok = ok && armed.out == 0 && m.prevSide == data && m.prevIn == data;
      st = armed.state;
      const ComponentStep fired = pul->tick(in, st, m);  // relay: the armed value fires as a one-tick pulse
      ok = ok && fired.out == data && fired.pulse;
      if constexpr (kSignalU8) ok = ok && m.prevIn == data && m.beacon;  // plane build: flag in beacon, value byte is the value
      else ok = ok && m.prevIn == (data | 128) && !m.beacon;              // shipped build: flag in bit 7, as before
      st = fired.state;
      const ComponentStep after = pul->tick(in, st, m);  // same input: no new edge, no hold after a relay fire
      ok = ok && after.out == 0;
    }
    check(ok, "PLANE PULSOR: relay arms on the edge, fires the same value next tick (1/10/64, and 100/200/255 when on), never refires; relay flag lives in prevIn bit 7 (off) / beacon (on)");
  }
  return fails;
}

}  // namespace lithokraft