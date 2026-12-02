// Exhaustive tests for signal_sat_u8.h (MCSL-8 phase 1, Master Chief 2026-12-02). Header-only, like
// signal_u8_selftest.h: signal_selftest.cpp includes it and calls runSatU8SelfTest() once. Runs in both
// LK_SIGNAL_U8 states (the helpers do not depend on the switch). Reference math is plain int / int64.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include "lithokraft/content/signal_sat_u8.h"

namespace lithokraft {

static inline uint64_t satU8Fnv(uint64_t h, uint64_t v) { h ^= v; return h * 1099511628211ull; }

static inline int runSatU8SelfTest() {
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  // 1-2: every (a, b) pair, add and sub, against the int reference.
  bool addOk = true, subOk = true, addMono = true, subMono = true, maxOk = true, minOk = true;
  uint64_t addHash = 1469598103934665603ull, subHash = 1469598103934665603ull;
  for (int a = 0; a < 256; ++a)
    for (int b = 0; b < 256; ++b) {
      const uint8_t ua = uint8_t(a), ub = uint8_t(b);
      const int sa = int(lkSatAddU8(ua, ub)), ss = int(lkSatSubU8(ua, ub));
      addOk = addOk && sa == std::min(a + b, 255);
      subOk = subOk && ss == std::max(a - b, 0);
      addMono = addMono && sa >= std::max(a, b) && sa == int(lkSatAddU8(ub, ua));  // never wraps below an operand; commutes
      subMono = subMono && ss <= a;                                                // never wraps above the minuend
      maxOk = maxOk && int(lkMaxU8(ua, ub)) == std::max(a, b);
      minOk = minOk && int(lkMinU8(ua, ub)) == std::min(a, b);
      addHash = satU8Fnv(addHash, uint64_t(sa));
      subHash = satU8Fnv(subHash, uint64_t(ss));
    }
  check(addOk, "SAT U8: lkSatAddU8 equals min(a + b, 255) for every (a, b) 0..255 (65536 pairs)");
  check(subOk, "SAT U8: lkSatSubU8 equals max(a - b, 0) for every (a, b) 0..255 (65536 pairs)");
  check(addMono, "SAT U8: lkSatAddU8 never wraps (result >= both operands) and commutes, all 65536 pairs");
  check(subMono, "SAT U8: lkSatSubU8 never wraps (result <= minuend), all 65536 pairs");
  check(maxOk && minOk, "SAT U8: lkMaxU8 / lkMinU8 equal std::max / std::min for every (a, b) 0..255");
  bool edge = lkSatAddU8(255, 1) == 255 && lkSatAddU8(255, 255) == 255 && lkSatAddU8(0, 0) == 0 &&
              lkSatSubU8(0, 1) == 0 && lkSatSubU8(0, 255) == 0 && lkSatSubU8(255, 255) == 0 && lkSatSubU8(255, 0) == 255;
  check(edge, "SAT U8: 255 + 1 stays 255, 0 - 1 stays 0 (named edges)");
  std::printf("  [info] SAT U8 table hashes: add %016llx sub %016llx\n", (unsigned long long)addHash, (unsigned long long)subHash);

  // 3: clamp from wider ints, including the int32 / int64 extremes.
  bool c32 = true, c64 = true;
  const int32_t e32[] = {INT32_MIN, INT32_MIN + 1, -65536, -257, -256, -255, -2, -1, 0, 1, 254, 255, 256, 257, 65535, 65536,
                         INT32_MAX - 1, INT32_MAX};
  for (int32_t v : e32) c32 = c32 && int(lkClampU8I32(v)) == int(std::clamp<int64_t>(v, 0, 255));
  for (int32_t v = -1000; v <= 1000; ++v) c32 = c32 && int(lkClampU8I32(v)) == int(std::clamp<int64_t>(v, 0, 255));
  const int64_t e64[] = {INT64_MIN, INT64_MIN + 1, int64_t(INT32_MIN) - 1, -1, 0, 255, 256, int64_t(INT32_MAX) + 1, INT64_MAX - 1,
                         INT64_MAX};
  for (int64_t v : e64) c64 = c64 && int(lkClampU8I64(v)) == int(std::clamp<int64_t>(v, 0, 255));
  uint32_t rng = 0x8BADF00Du;
  auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
  for (int i = 0; i < 1000000; ++i) {
    const int32_t v = int32_t(rnd());
    const int64_t w = (int64_t(rnd()) << 32) | int64_t(rnd());
    c32 = c32 && int(lkClampU8I32(v)) == int(std::clamp<int64_t>(v, 0, 255));
    c64 = c64 && int(lkClampU8I64(w)) == int(std::clamp<int64_t>(w, 0, 255));
  }
  check(c32, "SAT U8: lkClampU8I32 clamps to 0..255 at the int32 extremes, -1000..1000 and 1M random values");
  check(c64, "SAT U8: lkClampU8I64 clamps to 0..255 at the int64 extremes and 1M random values");

  // 4: decay chains of length 0..300, from every start value.
  bool chain1 = true, chainN = true, chainZero = true;
  for (int s = 0; s < 256; ++s) {
    uint8_t cur = uint8_t(s);
    for (int len = 0; len <= 300; ++len) {
      chain1 = chain1 && int(cur) == std::max(s - len, 0);  // decay 1 per block, len blocks
      cur = lkDecayU8(cur, 1);
    }
    for (int n = 1; n < 256; ++n) {
      uint8_t c = uint8_t(s);
      for (int len = 0; len <= 300; ++len) {
        chainN = chainN && int(c) == std::max(s - n * len, 0);
        c = lkDecayU8(c, uint8_t(n));
      }
    }
    uint8_t z = uint8_t(s);
    for (int len = 0; len <= 300; ++len) z = lkDecayU8(z, 0);
    chainZero = chainZero && int(z) == s;
  }
  check(chain1, "SAT U8: decay 1 per block, chains of 0..300 blocks from every start 0..255, equals max(s - len, 0) (no wrap to 255)");
  check(chainN, "SAT U8: decay n = 1..255, chains of 0..300 blocks from every start 0..255, equals max(s - n * len, 0)");
  check(chainZero, "SAT U8: decay 0 leaves every start value unchanged over 300 blocks");
  // 255-block reach (JD 1:03 PM ET): a full-strength signal reaches 0 after exactly 255 decays, stays 0 after.
  uint8_t r = 255;
  int reach = 0;
  for (int i = 0; i < 300; ++i) { r = lkDecayU8(r, 1); if (r != 0) reach = i + 1; }
  check(reach == 254 && r == 0, "SAT U8: 255 decays by 1 reach exactly 0 (last nonzero after 254 blocks) and stay 0 for 300");

  // 5: fan-in: summing many 255s and mixed values saturates, never wraps.
  bool fan = true;
  for (int n = 1; n <= 600; ++n) {
    uint8_t acc = 0;
    int ref = 0;
    for (int i = 0; i < n; ++i) { const uint8_t v = uint8_t((i * 37 + n) & 255); acc = lkSatAddU8(acc, v); ref = std::min(ref + int(v), 255); }
    fan = fan && int(acc) == ref;
  }
  check(fan, "SAT U8: fan-in of 1..600 mixed inputs saturates at 255 and matches the clamped running sum");
  return fails;
}

}  // namespace lithokraft