// Pin bands and saturating, branch-free signal math for Countor, If-Or, Edgeor and the Routor Via bands.
// Every cut point is derived from kMaxSignal (blocks.h, 64 for K). At 64 the tables are pinned by the
// static_asserts below, so behaviour and hashes are unchanged; change kMaxSignal and they rescale.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "lithokraft/content/blocks.h"

namespace lithokraft::components {

/// Branch-free min / max / clamp on small non-negative-range ints (|a - b| far below INT_MAX, so the
/// subtraction never wraps; the shift is an arithmetic shift, defined since C++20).
constexpr int minBF(int a, int b) { const int d = a - b; return b + (d & (d >> 31)); }
constexpr int maxBF(int a, int b) { const int d = a - b; return a - (d & (d >> 31)); }
/// Saturate a pin strength into [0, kMaxSignal]: no wraparound, no branch.
constexpr int satSignal(int v) { return minBF(maxBF(v, 0), kMaxSignal); }

/// If-Or RIGHT pin (index 0..kMaxSignal): 7 = use the static operator, else operator 0..5
/// (== != > >= < <=). 1..kMaxSignal splits into three pair-groups (N/3, N - 2*(N/3), N/3), each pair
/// split floor / ceil. At 64: widths 10 / 11 / 11 / 11 / 10 / 11, i.e. 1-10 == 11-21 != 22-32 > 33-43 >=
/// 44-53 < 54-64 <=.
constexpr std::array<uint8_t, kMaxSignal + 1> makeIforBandTable() {
  std::array<uint8_t, kMaxSignal + 1> a{};
  a[0] = 7;
  constexpr int n = kMaxSignal;
  constexpr int g0 = n / 3, g2 = n / 3, g1 = n - g0 - g2;
  constexpr int w[6] = {g0 / 2, g0 - g0 / 2, g1 / 2, g1 - g1 / 2, g2 / 2, g2 - g2 / 2};
  size_t s = 1;
  for (int op = 0; op < 6; ++op)
    for (int i = 0; i < w[op]; ++i) a[s++] = uint8_t(op);
  return a;
}
inline constexpr std::array<uint8_t, kMaxSignal + 1> kIforBand = makeIforBandTable();

/// Routor Via (index = Via strength 0..kMaxSignal): -1 = none / use the static aux mode, else mode
/// 0..2 (mode 1..3). 1..kMaxSignal splits N/3, N/3, remainder. At 64: 1-21 mode 1, 22-42 mode 2,
/// 43-64 mode 3 (cuts 22 and 43).
constexpr std::array<int8_t, kMaxSignal + 1> makeRoutorViaBandTable() {
  std::array<int8_t, kMaxSignal + 1> a{};
  constexpr int cut1 = 1 + kMaxSignal / 3, cut2 = 1 + 2 * (kMaxSignal / 3);
  a[0] = -1;
  for (int s = 1; s <= kMaxSignal; ++s) a[size_t(s)] = int8_t(int(s >= 1) + int(s >= cut1) + int(s >= cut2) - 1);
  return a;
}
inline constexpr std::array<int8_t, kMaxSignal + 1> kRoutorViaBand = makeRoutorViaBandTable();

/// Countor RIGHT pin (index 0..kMaxSignal): ceiling N. 0 (unpowered) = kMaxSignal, 1..kMaxSignal = themselves.
constexpr std::array<uint8_t, kMaxSignal + 1> makeCountorCeilingTable() {
  std::array<uint8_t, kMaxSignal + 1> a{};
  a[0] = uint8_t(kMaxSignal);
  for (int i = 1; i <= kMaxSignal; ++i) a[size_t(i)] = uint8_t(i);
  return a;
}
inline constexpr std::array<uint8_t, kMaxSignal + 1> kCountorCeiling = makeCountorCeilingTable();

// Identity at the current kMaxSignal. Compile fails if the derivation ever drifts from the shipped bands.
static_assert(kMaxSignal == 64, "pin bands below are pinned at 64; revisit the asserts when the range changes");
static_assert(satSignal(-5) == 0 && satSignal(0) == 0 && satSignal(37) == 37 && satSignal(64) == 64 &&
              satSignal(65) == 64 && satSignal(1000000) == 64);
static_assert(kIforBand[0] == 7 && kIforBand[1] == 0 && kIforBand[10] == 0 && kIforBand[11] == 1 &&
              kIforBand[21] == 1 && kIforBand[22] == 2 && kIforBand[32] == 2 && kIforBand[33] == 3 &&
              kIforBand[43] == 3 && kIforBand[44] == 4 && kIforBand[53] == 4 && kIforBand[54] == 5 &&
              kIforBand[64] == 5);
static_assert(kRoutorViaBand[0] == -1 && kRoutorViaBand[1] == 0 && kRoutorViaBand[21] == 0 &&
              kRoutorViaBand[22] == 1 && kRoutorViaBand[42] == 1 && kRoutorViaBand[43] == 2 &&
              kRoutorViaBand[64] == 2);
static_assert(kCountorCeiling[0] == kMaxSignal && kCountorCeiling[1] == 1 && kCountorCeiling[kMaxSignal] == kMaxSignal);

}  // namespace lithokraft::components
