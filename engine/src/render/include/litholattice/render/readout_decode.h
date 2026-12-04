// Seven-segment readout masks, decoded per texel (the CPU mirror of chunk_shading.glsl MODE_READOUT /
// MODE_READOUT3; the software renderer and the selftests share it).
// 2026-12-04 (JD, CloudAtlas CTAD-14 v2): three-digit readouts 000..255 (kShadeReadout3).
//   Mask encoding (v2 readout3): G = coverage (>= 128 draws), R = 16 x (1..7) tens a..g, 16 x (8..14) ones a..g,
//   B = 16 x (1..7) hundreds a..g (R = 0 there). Always three digits, leading zeros lit (007, 064, 255).
// The two-digit kShadeReadout (R ids only, value 0..99, tens blank below 10) is unchanged.
#pragma once
#include <cstdint>

namespace litholattice {

inline constexpr uint8_t kReadoutSeg7[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};  // a..g = bits 0..6

/// Segment slot of a mask texel: digit position (0 = hundreds, 1 = tens, 2 = ones) and segment 0..6 (a..g).
/// Returns false for texels that draw nothing (coverage < 128 or no id).
inline bool readoutTexelSlot(int r, int g, int b, int& pos, int& seg) {
  if (g < 128) return false;
  const int sr = (r + 8) / 16, sb = (b + 8) / 16;
  if (sr >= 1 && sr <= 14) { pos = sr >= 8 ? 2 : 1; seg = sr >= 8 ? sr - 8 : sr - 1; return true; }
  if (sb >= 1 && sb <= 7) { pos = 0; seg = sb - 1; return true; }
  return false;
}

/// Three-digit readout (kShadeReadout3): is this mask texel a lit segment of value v (0..255, leading zeros lit)?
inline bool readout3TexelLit(int r, int g, int b, int v) {
  int pos = 0, seg = 0;
  if (!readoutTexelSlot(r, g, b, pos, seg)) return false;
  const int d = pos == 0 ? (v / 100) % 10 : pos == 1 ? (v / 10) % 10 : v % 10;
  return ((kReadoutSeg7[d] >> seg) & 1) != 0;
}

/// Two-digit readout (kShadeReadout, unchanged rule): R ids only, value 0..99, tens blank below 10.
inline bool readout2TexelLit(int r, int g, int v) {
  if (g < 128) return false;
  const int seg = (r + 8) / 16;
  if (seg < 1 || seg > 14) return false;
  const bool ones = seg >= 8;
  if (!ones && v < 10) return false;
  const int d = ones ? v % 10 : (v / 10) % 10;
  return ((kReadoutSeg7[d] >> (ones ? seg - 8 : seg - 1)) & 1) != 0;
}

}  // namespace litholattice
