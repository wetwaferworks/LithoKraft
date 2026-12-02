// Pin bands and saturating, branch-free signal math for Countor, If-Or, Edgeor, the Routor Via bands
// and the Bitor control bands. Every cut point is derived from N = kMaxSignal (signal_range.h: 64, or
// 255 under LK_SIGNAL_U8). The *N templates build the table for any N, so tests can compare the 64 and
// 255 tables in either build; the static_asserts pin both (64 = the shipped bands, 255 = JD's x4 defaults,
// 1:12 PM ET 2026-12-02). Generic min/max/sat helpers for the plane are Chief's lane; these stay local.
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
/// Saturate a pin strength into [0, N]: no wraparound, no branch.
template <int N>
constexpr int satSignalN(int v) { return minBF(maxBF(v, 0), N); }
constexpr int satSignal(int v) { return satSignalN<kMaxSignal>(v); }

/// If-Or RIGHT pin (index 0..N): 7 = use the static operator, else operator 0..5 (== != > >= < <=).
/// 1..N splits into three pair-groups (N/3, N - 2*(N/3), N/3), each pair split floor / ceil.
/// At 64: 1-10 == 11-21 != 22-32 > 33-43 >= 44-53 < 54-64 <=.
/// At 255: 1-42 == 43-85 != 86-127 > 128-170 >= 171-212 < 213-255 <=.
template <int N>
constexpr std::array<uint8_t, N + 1> makeIforBandTableN() {
  std::array<uint8_t, N + 1> a{};
  a[0] = 7;
  constexpr int g0 = N / 3, g2 = N / 3, g1 = N - g0 - g2;
  constexpr int w[6] = {g0 / 2, g0 - g0 / 2, g1 / 2, g1 - g1 / 2, g2 / 2, g2 - g2 / 2};
  size_t s = 1;
  for (int op = 0; op < 6; ++op)
    for (int i = 0; i < w[op]; ++i) a[s++] = uint8_t(op);
  return a;
}
constexpr std::array<uint8_t, kMaxSignal + 1> makeIforBandTable() { return makeIforBandTableN<kMaxSignal>(); }
inline constexpr std::array<uint8_t, kMaxSignal + 1> kIforBand = makeIforBandTable();

/// Routor Via (index = Via strength 0..N): -1 = none / use the static aux mode, else mode 0..2
/// (mode 1..3). 1..N splits N/3, N/3, remainder. At 64: cuts 22 and 43. At 255: 1-85 / 86-170 / 171-255.
template <int N>
constexpr std::array<int8_t, N + 1> makeRoutorViaBandTableN() {
  std::array<int8_t, N + 1> a{};
  constexpr int cut1 = 1 + N / 3, cut2 = 1 + 2 * (N / 3);
  a[0] = -1;
  for (int s = 1; s <= N; ++s) a[size_t(s)] = int8_t(int(s >= 1) + int(s >= cut1) + int(s >= cut2) - 1);
  return a;
}
constexpr std::array<int8_t, kMaxSignal + 1> makeRoutorViaBandTable() { return makeRoutorViaBandTableN<kMaxSignal>(); }
inline constexpr std::array<int8_t, kMaxSignal + 1> kRoutorViaBand = makeRoutorViaBandTable();

/// Countor RIGHT pin (index 0..N): ceiling. 0 (unpowered) = N, 1..N = themselves.
template <int N>
constexpr std::array<uint8_t, N + 1> makeCountorCeilingTableN() {
  std::array<uint8_t, N + 1> a{};
  a[0] = uint8_t(N);
  for (int i = 1; i <= N; ++i) a[size_t(i)] = uint8_t(i);
  return a;
}
constexpr std::array<uint8_t, kMaxSignal + 1> makeCountorCeilingTable() { return makeCountorCeilingTableN<kMaxSignal>(); }
inline constexpr std::array<uint8_t, kMaxSignal + 1> kCountorCeiling = makeCountorCeilingTable();

/// Bitor BACK control (index 0..N): op 0 AND, 1 OR, 2 XOR, 3 NOR in four even quarters of (N + 1) / 4;
/// the top value N falls in the last quarter. At 64: 0-15 / 16-31 / 32-47 / 48-64 (JD 6:39 AM ET
/// 2026-11-12, locked; unchanged). At 255: 0-63 / 64-127 / 128-191 / 192-255 (JD 1:12 PM ET 2026-12-02).
template <int N>
constexpr std::array<uint8_t, N + 1> makeBitorOpBandTableN() {
  std::array<uint8_t, N + 1> a{};
  constexpr int q = (N + 1) / 4;
  for (int c = 0; c <= N; ++c) a[size_t(c)] = uint8_t(minBF(c / q, 3));
  return a;
}
inline constexpr std::array<uint8_t, kMaxSignal + 1> kBitorOpBand = makeBitorOpBandTableN<kMaxSignal>();
/// Bit places the Bitor's NOR covers: the smallest all-ones mask holding N (0x7f at 64, 0xff at 255).
template <int N>
constexpr int bitorBitMaskN() { int m = 1; while (m < N) m = (m << 1) | 1; return m; }
inline constexpr int kBitorBitMask = bitorBitMaskN<kMaxSignal>();

// ---- Pinned at 64 (the shipped bands; behaviour and hashes unchanged on the OFF path) ----
namespace pin64 {
inline constexpr auto kIfor = makeIforBandTableN<64>();
inline constexpr auto kVia = makeRoutorViaBandTableN<64>();
inline constexpr auto kCeil = makeCountorCeilingTableN<64>();
inline constexpr auto kBitor = makeBitorOpBandTableN<64>();
static_assert(satSignalN<64>(-5) == 0 && satSignalN<64>(0) == 0 && satSignalN<64>(37) == 37 &&
              satSignalN<64>(64) == 64 && satSignalN<64>(65) == 64 && satSignalN<64>(1000000) == 64);
static_assert(kIfor[0] == 7 && kIfor[1] == 0 && kIfor[10] == 0 && kIfor[11] == 1 && kIfor[21] == 1 &&
              kIfor[22] == 2 && kIfor[32] == 2 && kIfor[33] == 3 && kIfor[43] == 3 && kIfor[44] == 4 &&
              kIfor[53] == 4 && kIfor[54] == 5 && kIfor[64] == 5);
static_assert(kVia[0] == -1 && kVia[1] == 0 && kVia[21] == 0 && kVia[22] == 1 && kVia[42] == 1 &&
              kVia[43] == 2 && kVia[64] == 2);
static_assert(kCeil[0] == 64 && kCeil[1] == 1 && kCeil[64] == 64);
static_assert(kBitor[0] == 0 && kBitor[15] == 0 && kBitor[16] == 1 && kBitor[31] == 1 && kBitor[32] == 2 &&
              kBitor[47] == 2 && kBitor[48] == 3 && kBitor[64] == 3);
static_assert(bitorBitMaskN<64>() == 0x7f);
}  // namespace pin64

// ---- Pinned at 255 (JD's x4 defaults, rules sheet section e) ----
namespace pin255 {
inline constexpr auto kIfor = makeIforBandTableN<255>();
inline constexpr auto kVia = makeRoutorViaBandTableN<255>();
inline constexpr auto kCeil = makeCountorCeilingTableN<255>();
inline constexpr auto kBitor = makeBitorOpBandTableN<255>();
static_assert(satSignalN<255>(-1) == 0 && satSignalN<255>(254) == 254 && satSignalN<255>(255) == 255 &&
              satSignalN<255>(256) == 255 && satSignalN<255>(1000000) == 255);
static_assert(kIfor[0] == 7 && kIfor[1] == 0 && kIfor[42] == 0 && kIfor[43] == 1 && kIfor[85] == 1 &&
              kIfor[86] == 2 && kIfor[127] == 2 && kIfor[128] == 3 && kIfor[170] == 3 && kIfor[171] == 4 &&
              kIfor[212] == 4 && kIfor[213] == 5 && kIfor[255] == 5);
static_assert(kVia[0] == -1 && kVia[1] == 0 && kVia[85] == 0 && kVia[86] == 1 && kVia[170] == 1 &&
              kVia[171] == 2 && kVia[255] == 2);
static_assert(kCeil[0] == 255 && kCeil[1] == 1 && kCeil[255] == 255);
static_assert(kBitor[0] == 0 && kBitor[63] == 0 && kBitor[64] == 1 && kBitor[127] == 1 && kBitor[128] == 2 &&
              kBitor[191] == 2 && kBitor[192] == 3 && kBitor[255] == 3);
static_assert(bitorBitMaskN<255>() == 0xff);
}  // namespace pin255

// The live tables are the pinned ones for whichever range is compiled in.
static_assert(kIforBand[0] == 7 && kIforBand[kMaxSignal] == 5 && kRoutorViaBand[0] == -1 &&
              kRoutorViaBand[kMaxSignal] == 2 && kCountorCeiling[0] == kMaxSignal &&
              kCountorCeiling[kMaxSignal] == kMaxSignal && kBitorOpBand[kMaxSignal] == 3 &&
              kBitorBitMask >= kMaxSignal);

}  // namespace lithokraft::components