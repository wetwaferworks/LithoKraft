// 8-bit Trace (LK_SIGNAL_U8) stage 6: the 256-shade wire ramp, blended from the 65-entry Trace palette rows.
// Header-only and engine-neutral (no game types). This is the ONE place that defines how a plane level 0..255
// becomes a colour; swap traceRampBlend (or the position split) to change the look everywhere at once.
//   * Colour space: the palette rows' own 0xAARRGGBB (8 bits per channel as stored), linear per channel, no gamma
//     round trip, so every blended texel lies on the segment between two palette entries.
//   * Position: level 0..255 maps onto entry positions 0..64 as p = level * 64 / 255 (exact integer split below).
//     Level 0 is entry 0 and level 255 is entry 64 exactly, so both endpoints are identical to today's ramp.
//   * Data: none on the GPU side. A shader can run the same two-fetch blend from the existing 65-wide row (the split
//     below is what it would mirror); a 256-wide row built by traceRampBuild256 is 1 KiB per row if a build prefers
//     a texture. Written 2026-12-02, not yet compiled or run.
#pragma once
#include <cstdint>

namespace litholattice {

inline constexpr int kTraceRampEntries = 65;   ///< the authored palette row width (entries 0..64)
inline constexpr int kTraceRampShades = 256;   ///< plane levels 0..255

/// Where a plane level sits between two palette entries: entry `lo`, entry `hi` (= lo + 1, clamped to 64) and the
/// weight of `hi` in 0..254 out of 255. Level 255 gives lo = hi = 64, weight 0.
struct TraceRampPos { int lo; int hi; int w255; };
constexpr TraceRampPos traceRampPos(int level) {
  const int l = level < 0 ? 0 : level > 255 ? 255 : level;
  const int num = l * 64;  // 0..16320
  const int lo = num / 255, w = num % 255;
  return {lo, lo < 64 ? lo + 1 : 64, w};
}

/// The position the WIRE shader uses for a lit wire (level >= 1): the same split, but never below entry 1, because entry 0
/// is the ramp's red start and today's lit wires start at entry 1 (level 0 = unpowered keeps its own dark look, outside
/// the ramp). Mirrors wireRamp256() in chunk_shading.glsl: num = max(level * 64, 255).
constexpr TraceRampPos traceRampLitPos(int level) {
  const int l = level < 1 ? 1 : level > 255 ? 255 : level;
  const int num = l * 64 < 255 ? 255 : l * 64;
  const int lo = num / 255, w = num % 255;
  return {lo, lo < 64 ? lo + 1 : 64, w};
}

/// One blended texel: palette row (kTraceRampEntries colours, 0xAARRGGBB) at a plane level, rounding to nearest.
inline uint32_t traceRampBlend(const uint32_t* row65, int level) {
  const TraceRampPos p = traceRampPos(level);
  const uint32_t a = row65[p.lo], b = row65[p.hi];
  if (p.w255 == 0) return a;  // exact entries, so the endpoints (and every exact hit) are bit-identical
  uint32_t out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    const int ca = int((a >> shift) & 0xFF), cb = int((b >> shift) & 0xFF);
    out |= uint32_t((ca * (255 - p.w255) + cb * p.w255 + 127) / 255) << shift;
  }
  return out;
}

/// The whole ramp: out256[level] for level 0..255.
inline void traceRampBuild256(const uint32_t* row65, uint32_t* out256) {
  for (int l = 0; l < kTraceRampShades; ++l) out256[l] = traceRampBlend(row65, l);
}

}  // namespace litholattice
