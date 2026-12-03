// 8-bit Trace (LK_SIGNAL_U8) stage 7: checks for the wire level carrier (shade byte + 2 fine bits in the vertex mode
// byte) and the shader-side decode it must match. Header-only; the render selftest group calls
// runWireLevelSelfTest() once. Pure maths, independent of the flag. Written 2026-12-02, not yet compiled or run.
#pragma once
#include <cstdio>
#include <cstdint>
#include "litholattice/render/renderer.h"
#include "litholattice/render/trace_ramp.h"
#include "litholattice/world/chunk.h"
#include "litholattice/world/mesh_input.h"

namespace lithokraft {

inline int runWireLevelSelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  bool rt = true, range = true, mono = true, zero = true;
  for (int l = 0; l < 256; ++l) {
    const int sh = signalWireShade(l), fn = signalWireFine(l);
    rt = rt && signalWireLevel(sh, fn) == l;
    range = range && sh >= 0 && sh <= 64 && fn >= 0 && fn <= 3;
    if (l > 0) mono = mono && signalWireShade(l - 1) <= sh;
    zero = zero && ((l == 0) == (sh == 0));
  }
  check(rt, "WIRE LEVEL: shade + fine rebuild the exact plane level for every level 0..255");
  check(range, "WIRE LEVEL: shade stays 0..64 (the baked layer range) and fine fits two bits");
  check(mono && zero, "WIRE LEVEL: shade is monotonic, 0 only for level 0, level 255 gives 64");
  check(signalWireShade(255) == 64 && signalWireFine(255) == 2 && signalWireShade(1) == 1 && signalWireFine(1) == 0,
        "WIRE LEVEL: the ends (1 -> shade 1 fine 0, 255 -> shade 64 fine 2)");
  // Carrier: fine in mode bits 6..7 leaves the real mode (kShadeModeMask) and the shade/bit-7 value byte untouched.
  bool pack = true;
  for (int mode = 0; mode <= int(kShadeModeMask); ++mode)
    for (int fn = 0; fn < 4; ++fn) {
      const uint8_t m = uint8_t(mode | (fn << 6));
      pack = pack && (m & kShadeModeMask) == mode && ((m >> 6) & 3) == fn;
    }
  check(pack, "WIRE LEVEL: fine in mode bits 6..7 round-trips and never changes the masked mode");
  bool baked = true;
  for (int sh = 0; sh <= 64; ++sh) baked = baked && ((sh | 128) & 127) == sh && ((sh | 128) & 128) == 128;
  check(baked, "WIRE LEVEL: the baked value byte (shade low bits + bit 7) is unchanged by the carrier");
  // Shader decode (chunk_shading.glsl wireLevel8): vVal = value | (fine << 8), level = 4 * (vVal & 127) - 3 + ((vVal >> 8) & 3).
  bool glsl = true;
  for (int l = 0; l < 256; ++l) {
    const int vVal = (signalWireShade(l) | 128) | (signalWireFine(l) << 8);
    const int sh = vVal & 127;
    const int dec = sh <= 0 ? 0 : (4 * sh - 3 + ((vVal >> 8) & 3) > 255 ? 255 : 4 * sh - 3 + ((vVal >> 8) & 3));
    glsl = glsl && dec == l;
  }
  check(glsl, "WIRE LEVEL: the shader's decode of (value | fine << 8) returns the exact level, baked flag set or not");
  // Lit ramp position (mirrors wireRamp256): never below entry 1, monotonic, 255 is entry 64.
  bool lit = traceRampLitPos(255).lo == 64 && traceRampLitPos(255).w255 == 0 && traceRampLitPos(1).lo == 1 && traceRampLitPos(1).w255 == 0;
  for (int l = 1; l < 256; ++l) {
    const TraceRampPos p = traceRampLitPos(l);
    lit = lit && p.lo >= 1 && p.hi <= 64 && p.w255 >= 0 && p.w255 < 255;
    if (l > 1) { const TraceRampPos q = traceRampLitPos(l - 1); lit = lit && (q.lo * 255 + q.w255) <= (p.lo * 255 + p.w255); }
  }
  check(lit, "WIRE LEVEL: the lit-wire ramp position is in 1..64, monotonic, exact at 255");
  MeshInput in;  // flag-off / no-signal MeshInput: the carrier stays empty and reads 0
  check(in.sig.empty() && in.sigAt(0) == 0 && in.sigAt(kMeshPadVolume - 1) == 0, "WIRE LEVEL: an empty carrier reads level 0 and costs no per-cell bytes");
  return fails;
}

}  // namespace lithokraft