// Saturating, branch-free uint8 signal math for the 8-bit Trace upgrade (LK_SIGNAL_U8; JD 2026-12-02 1:01 PM ET:
// signal 0..255, all math saturates, never wraps). Valid as C99 and C++: static inline, no templates, no
// namespace, no branches (every compare becomes a mask), so the loops auto-vectorize (SSE2 / AVX2 / NEON).
// Rules for callers (Herominde's checklist item 1): never use ++ / -- / += on a raw uint8_t signal; every add,
// side-sum, Bitor result, decay and narrowing cast from a wider int goes through these.
// Independent of the LK_SIGNAL_U8 switch and of kMaxSignal: these clamp to the full 0..255 byte. A caller
// that needs the shipped 0..64 range (switch off) clamps with satSignal (components/pin_bands.h) as before.
#pragma once
#include <stdint.h>

/// a + b, clamped to 255. (a + b) fits in unsigned; the carry past 255 is smeared into a 0xFF mask.
static inline uint8_t lkSatAddU8(uint8_t a, uint8_t b) {
  const unsigned s = (unsigned)a + (unsigned)b;
  return (uint8_t)(s | (0u - (unsigned)(s > 255u)));
}

/// a - b, clamped to 0 (the decay primitive). The mask is all ones only when a >= b.
static inline uint8_t lkSatSubU8(uint8_t a, uint8_t b) {
  return (uint8_t)((unsigned)((int)a - (int)b) & (0u - (unsigned)(a >= b)));
}

/// Decay by n (lkSatSubU8): decay 1 per block is lkDecayU8(s, 1). Never goes below 0, never wraps to 255.
static inline uint8_t lkDecayU8(uint8_t s, uint8_t n) { return lkSatSubU8(s, n); }

/// Clamp a wider int to 0..255: negatives -> 0, above 255 -> 255. Works on the unsigned image so there is
/// no reliance on arithmetic right shift of a negative value.
static inline uint8_t lkClampU8I32(int32_t v) {
  const unsigned neg = 0u - (unsigned)(v < 0);
  unsigned u = (unsigned)v & ~neg;
  u |= 0u - (unsigned)(u > 255u);
  return (uint8_t)u;
}

/// Same for int64_t (INT64_MIN..INT64_MAX).
static inline uint8_t lkClampU8I64(int64_t v) {
  const uint64_t neg = (uint64_t)0 - (uint64_t)(v < 0);
  uint64_t u = (uint64_t)v & ~neg;
  u |= (uint64_t)0 - (uint64_t)(u > 255u);
  return (uint8_t)u;
}

/// max / min of two signals, branch-free.
static inline uint8_t lkMaxU8(uint8_t a, uint8_t b) { return (uint8_t)(a ^ ((a ^ b) & (0u - (unsigned)(a < b)))); }
static inline uint8_t lkMinU8(uint8_t a, uint8_t b) { return (uint8_t)(b ^ ((a ^ b) & (0u - (unsigned)(a < b)))); }