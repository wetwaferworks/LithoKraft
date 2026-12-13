// Seven-segment readout masks, decoded per texel (the CPU mirror of chunk_shading.glsl MODE_READOUT /
// MODE_READOUT3; the software renderer and the selftests share it).
// 2026-12-04 (JD, CloudAtlas CTAD-14 v2): three-digit readouts 000..255 (kShadeReadout3).
// 2026-12-04 L5: full-height 1 and 4 (readout3KeyLit) and the Trace centre readout (wireReadout3Kind, wire art v3).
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

/// Three-digit readout without caps (segments only; kept for callers that cannot see the neighbours).
inline bool readout3TexelLit(int r, int g, int b, int v) {
  int pos = 0, seg = 0;
  if (!readoutTexelSlot(r, g, b, pos, seg)) return false;
  const int d = pos == 0 ? (v / 100) % 10 : pos == 1 ? (v / 10) % 10 : v % 10;
  return ((kReadoutSeg7[d] >> seg) & 1) != 0;
}

/// 2026-12-04 L5 (CloudAtlas 8-bit digit system v2): segment key of a texel, the CPU mirror of chunk_shading.glsl rd3Key:
/// 1..14 = R id (tens / ones a..g), 15..21 = hundreds a..g, 0 = no segment (coverage < 128 or no id).
inline int readout3Key(int r, int g, int b) {
  if (g < 128) return 0;
  const int sr = (r + 8) / 16, sb = (b + 8) / 16;
  if (sr >= 1 && sr <= 14) return sr;
  return (sb >= 1 && sb <= 7) ? 14 + sb : 0;
}

/// Full-height 1 and 4 (JD, CloudAtlas v2 "caps"): the extra cells are tagged as segment a / d and light when the digit is
/// 1 (a and d, right cell) or 4 (a left and right cells, d right cell). leftKey / rightKey = readout3Key of the texels one
/// digit cell (1/32 tile) to the left / right; a different key there means this texel is in the glyph's first / last column.
/// Mirror of chunk_shading.glsl rd3Lit.
inline bool readout3KeyLit(int key, int v, int leftKey, int rightKey) {
  if (key <= 0) return false;
  const int pos = key > 14 ? 0 : (key >= 8 ? 2 : 1), seg = key > 14 ? key - 15 : (key >= 8 ? key - 8 : key - 1);
  const int d = pos == 0 ? (v / 100) % 10 : pos == 1 ? (v / 10) % 10 : v % 10;
  if ((kReadoutSeg7[d] >> seg) & 1) return true;
  if ((d != 1 && d != 4) || (seg != 0 && seg != 3)) return false;
  const bool x0 = leftKey != key, x2 = rightKey != key;
  return seg == 0 ? ((d == 1 && x2) || (d == 4 && (x0 || x2))) : x2;
}

/// 2026-12-13 L8 (JD, CloudAtlas three-digit readouts v2 art): mask alpha cap codes on the segment a / d cells of each
/// digit slot: 254 = lit for 1 and 4 (x2 y0), 253 = 4 only (x0 y0), 252 = 1, 4 and 7 (x2 y6, the 7 stem reaches the bottom
/// row). Alpha 255 keeps the neighbour rule (readout3KeyLit), so the CTAD-14 v2, Countor and wire masks decode as before.
/// Mirror of chunk_shading.glsl rd3IsCode / rd3CodeLit / rd3Ring.
inline bool readout3IsCode(int a) { return a >= 252 && a <= 254; }
inline bool readout3CodeLit(int key, int a, int v) {
  if (key <= 0) return false;
  const int pos = key > 14 ? 0 : (key >= 8 ? 2 : 1), seg = key > 14 ? key - 15 : (key >= 8 ? key - 8 : key - 1);
  const int d = pos == 0 ? (v / 100) % 10 : pos == 1 ? (v / 10) % 10 : v % 10;
  if ((kReadoutSeg7[d] >> seg) & 1) return true;
  if (seg != 0 && seg != 3) return false;
  return a == 254 ? (d == 1 || d == 4) : a == 253 ? d == 4 : a == 252 ? (d == 1 || d == 4 || d == 7) : false;
}
/// Memor ring square (R = 240, index 15; G = coverage): lit when the stored value is above 0. G < 128 (the G = 1 corner
/// marks in every v2 mask) never draws.
inline bool readout3Ring(int r, int g, int b) { return g >= 128 && (r + 8) / 16 == 15 && b < 8; }
/// The full L8 texel rule (ring, alpha codes, else the neighbour rule); leftKey / rightKey as readout3KeyLit.
inline bool readout3TexelLitA(int r, int g, int b, int a, int v, int leftKey, int rightKey) {
  if (readout3Ring(r, g, b)) return v > 0;
  const int key = readout3Key(r, g, b);
  if (key <= 0) return false;
  return readout3IsCode(a) ? readout3CodeLit(key, a, v) : readout3KeyLit(key, v, leftKey, rightKey);
}

/// Trace centre readout (CloudAtlas wire v3): 0 = off the plate (mask alpha < 128), 1 = plate, 2 = unlit segment, 3 = lit.
inline int wireReadout3Kind(int a, int key, int v, int leftKey, int rightKey) {
  if (a < 128) return 0;
  if (key == 0) return 1;
  return readout3KeyLit(key, v, leftKey, rightKey) ? 3 : 2;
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
