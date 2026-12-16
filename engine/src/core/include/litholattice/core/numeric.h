// lerp, midpoint — the in-house replacements for std::lerp and
// std::midpoint (C++20 <cmath>/<numeric>). Foundation laid ahead of its
// stage like core/bitcast.h: the census found zero call sites in
// engine/game (the facilities live only inside LithoRoot today), so the
// contract here is simply "the standard's semantics, spelled in house",
// pinned by the differential test (tools/nostd_diff_test.cpp) against the
// vendor originals over finite values and the documented edge cases.
//
// lerp follows the standard's algorithm exactly: exact at t == 0 and
// t == 1, monotonic in t for finite a, b, and computed as t*b + (1-t)*a
// when a and b straddle zero (where a + t*(b-a) can overflow), else as
// a + t*(b-a) clamped so rounding never crosses the nearer endpoint.
// NaN propagates: any NaN input yields NaN.
//
// midpoint for integers is the overflow-free form: the sum is never
// formed, and a non-integral mean rounds TOWARD THE FIRST ARGUMENT —
// that is the standard's rule, and it is exactly the kind of quiet
// vendor-visible behavior this campaign exists to pin down in house
// (the first differential run caught this header guessing "toward
// negative infinity" instead; the vendor probe convicted it, and the
// rule recorded here is the measured one). For floating point it is
// (a + b) / 2 with the overflow-safe halving form when the sum would
// overflow, matching the standard's result on every finite pair the
// test exercises.
#pragma once
#include <cstdint>
#include <limits>
#include <type_traits>

namespace litholattice {

template <class T>
constexpr T lerp(T a, T b, T t) {
  if (a != a || b != b || t != t) return std::numeric_limits<T>::quiet_NaN();
  if ((a <= 0 && b >= 0) || (a >= 0 && b <= 0)) return t * b + (1 - t) * a;
  if (t == 1) return b;
  const T x = a + t * (b - a);
  if ((t > 1) == (b > a)) return b < x ? x : b;
  return b > x ? x : b;
}

namespace midpoint_detail {
// Integers: midpoint(a, b) = a + (b - a) / 2 with the halving applied to
// the non-negative distance, so a non-integral mean rounds toward a.
// The distance is formed in the unsigned twin, where the difference of
// two in-range values is exact and cannot overflow; the sum is never
// formed.
template <class T>
constexpr T midpointSigned(T a, T b) {
  using U = typename std::make_unsigned<T>::type;
  if (a <= b) return static_cast<T>(a + static_cast<T>((static_cast<U>(b) - static_cast<U>(a)) >> 1));
  return static_cast<T>(a - static_cast<T>((static_cast<U>(a) - static_cast<U>(b)) >> 1));
}
template <class T>
constexpr T midpointUnsigned(T a, T b) {
  if (a <= b) return static_cast<T>(a + ((b - a) >> 1));
  return static_cast<T>(a - ((a - b) >> 1));
}
}  // namespace midpoint_detail

template <class T>
constexpr T midpoint(T a, T b) {
  if constexpr (std::is_floating_point<T>::value) {
    if (a != a || b != b) return std::numeric_limits<T>::quiet_NaN();
    const T hi = a < b ? b : a, lo = a < b ? a : b;
    const T half = std::numeric_limits<T>::max() / 2;
    // The plain sum overflows only for huge same-signed pairs; halve
    // first there. Opposite signs can never overflow the sum.
    if ((a < 0) == (b < 0) && (hi > half || lo < -half)) return a / 2 + b / 2;
    return (a + b) / 2;
  } else if constexpr (std::is_signed<T>::value) {
    return midpoint_detail::midpointSigned(a, b);
  } else {
    return midpoint_detail::midpointUnsigned(a, b);
  }
}

}  // namespace litholattice
