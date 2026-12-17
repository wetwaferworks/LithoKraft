// Mathematical constants — the in-house replacement for <numbers>
// (std::numbers), written out once, in the build environment, instead of
// inherited from whichever vendor library a toolchain ships.
//
// Why (JD's ruling, 2026-12-15): the values ARE the risk surface. pi is pi
// in every conforming library today, but the house does not build
// deterministic generation on "today" — procgen's hash-pinned world
// generation takes its pi from here, spelled to full precision in this
// file, and the differential test (tools/nostd_diff_test.cpp) pins every
// constant bit-for-bit against the vendor value it replaces.
//
// Minimal surface by design: only the constants the tree actually uses
// (census, docs/NOSTD-CENSUS-2026-12-15.md — that is pi, in double and in
// pi_v<T> form). Add a constant when a conversion needs it, with its full
// precision literal and a differential-test entry, not before.
#pragma once

namespace litholattice::constants {

/// pi, as a double: the nearest double to the true value — bit-identical
/// to std::numbers::pi (the literal below is the one core/math.h already
/// carried locally for kDegToRad, now with one home).
inline constexpr double pi = 3.14159265358979323846;

/// pi_v<T>: the nearest T to the true value, for T in {float, double,
/// long double} — bit-identical to std::numbers::pi_v<T>. The literal is
/// carried at long-double precision so the conversion to T rounds once,
/// correctly, exactly as the vendor constant does.
template <class T>
inline constexpr T pi_v = static_cast<T>(3.141592653589793238462643383279502884L);

}  // namespace litholattice::constants
