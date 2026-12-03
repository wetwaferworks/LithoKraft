// 8-bit Trace (LK_SIGNAL_U8) stage 6: checks for the 256-shade wire ramp (trace_ramp.h). Header-only; the render
// selftest group calls runTraceRampSelfTest() once. Pure maths, independent of the flag. Written 2026-12-02,
// not yet compiled or run.
#pragma once
#include <cstdio>
#include <cstdint>
#include <vector>
#include "litholattice/render/trace_ramp.h"

namespace lithokraft {

inline int runTraceRampSelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  // A synthetic 65-entry row with distinct channels per entry (a stand-in for a purple ramp; opaque).
  std::vector<uint32_t> row(kTraceRampEntries);
  for (int i = 0; i < kTraceRampEntries; ++i)
    row[size_t(i)] = 0xFF000000u | (uint32_t(20 + 3 * i) << 16) | (uint32_t(10 + i) << 8) | uint32_t(255 - 2 * i);
  std::vector<uint32_t> ramp(kTraceRampShades);
  traceRampBuild256(row.data(), ramp.data());
  check(ramp[0] == row[0] && ramp[255] == row[64], "TRACE RAMP: level 0 and level 255 are identical to palette entries 0 and 64");
  bool pos = traceRampPos(0).lo == 0 && traceRampPos(255).lo == 64 && traceRampPos(255).hi == 64 && traceRampPos(255).w255 == 0;
  for (int l = 0; l < 256; ++l) {
    const TraceRampPos p = traceRampPos(l);
    pos = pos && p.lo >= 0 && p.hi <= 64 && p.hi >= p.lo && p.w255 >= 0 && p.w255 < 255;
    if (l > 0) { const TraceRampPos q = traceRampPos(l - 1); pos = pos && (q.lo * 255 + q.w255) <= (p.lo * 255 + p.w255); }
  }
  check(pos, "TRACE RAMP: the level-to-position split is in range and monotonic over 0..255");
  bool between = true, mono = true;
  for (int l = 0; l < 256; ++l) {
    const TraceRampPos p = traceRampPos(l);
    for (int shift = 0; shift < 32; shift += 8) {
      const int a = int((row[size_t(p.lo)] >> shift) & 0xFF), b = int((row[size_t(p.hi)] >> shift) & 0xFF), c = int((ramp[size_t(l)] >> shift) & 0xFF);
      if (c < (a < b ? a : b) || c > (a > b ? a : b)) between = false;
    }
    if (l > 0 && ((ramp[size_t(l)] >> 16) & 0xFF) < ((ramp[size_t(l - 1)] >> 16) & 0xFF)) mono = false;
  }
  check(between, "TRACE RAMP: every blended channel lies between its two neighbouring palette channels");
  check(mono, "TRACE RAMP: the red channel (rising in the test row) never decreases with level");
  check((ramp[128] >> 24) == 0xFF, "TRACE RAMP: alpha stays opaque through the blend");
  return fails;
}

}  // namespace lithokraft
