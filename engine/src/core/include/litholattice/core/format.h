// format() — the house string builder; the in-house replacement for
// std::format at the sites that use it (today: exactly one surface, the
// Trace components' describe() strings — census,
// docs/NOSTD-CENSUS-2026-12-15.md).
//
// Why (JD's ruling, 2026-12-15): std::format's rendering rules for floats
// are a vendor implementation detail wearing a standard's clothes, and the
// describe() strings are pinned by tests and read by tools. The house
// spells the rendering itself, for exactly the spec subset the tree uses,
// and proves it against the vendor original with a differential test
// (tools/nostd_diff_test.cpp) before any site adopts it.
//
// SUPPORTED SURFACE — deliberately only what the tree uses:
//   {}        next argument, plain rendering
//   {:.Nf}    fixed-point with N decimals (N in 0..9); floating args only
//   {:0Wx}    zero-padded lowercase hex, total width W; integer args only
//   {:0W}     zero-padded decimal, total width W; integer args only
//   {:x}      lowercase hex; integer args only
//   {{ }}     literal braces
// Argument types: string-like (const char*, std::string, std::string_view),
// char, bool ("true"/"false"), every standard integer type, and float /
// double — floating args are supported ONLY through {:.Nf}; a plain {} on
// a float renders the loud marker "{float-without-spec}" instead of a
// number (shortest-round-trip rendering is the vendor behavior this
// header exists to not inherit, and a silent wrong number in a describe
// string is worse than a visible one). A spec
// outside this surface is a contract violation: it is emitted literally,
// braces and all, so the mistake is visible in the output and greppable —
// extend this header (and its differential test) before using a new spec.
//
// EXACTNESS of {:.Nf}: the rendering is computed on the value's exact
// binary expansion — the double is decomposed into mantissa x 2^e, the
// mantissa is multiplied by 10^N in exact 128-bit integer arithmetic,
// and the result is rounded to the nearest integer, ties to even. That
// is the same result std::format produces, with no floating-point
// operation after the decomposition, so no rounding error can enter.
// The proven domain is every finite double whose rounded scaled value
// fits in 64 bits (|value| * 10^N < 2^64) — the tree's one float site
// (note frequencies, {:.1f}, values under 13,000) sits deep inside it,
// and the differential test verifies the algorithm against the vendor
// original over millions of values. Outside the domain the header still
// renders (a floating-point fallback path) but the last digit is not
// guaranteed; no call site comes near that line. NaN renders "nan",
// infinities "inf" / "-inf", negative zero keeps its sign, exactly as
// std::format does.
//
// Integer rendering (decimal and hex) is done by hand in this header and
// is exact for every value of every supported integer type.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace litholattice {
namespace format_detail {

enum class ArgKind { kStr, kChar, kBool, kSInt, kUInt, kFloat };

struct Arg {
  ArgKind kind = ArgKind::kStr;
  std::string_view str{};
  long long si = 0;
  unsigned long long ui = 0;
  double f = 0.0;
};

inline Arg makeArg(const char* s) {
  Arg a;
  a.kind = ArgKind::kStr;
  a.str = s ? std::string_view(s) : std::string_view();
  return a;
}
inline Arg makeArg(std::string_view s) {
  Arg a;
  a.kind = ArgKind::kStr;
  a.str = s;
  return a;
}
inline Arg makeArg(const std::string& s) {
  Arg a;
  a.kind = ArgKind::kStr;
  a.str = s;
  return a;
}
inline Arg makeArg(char c) {
  Arg a;
  a.kind = ArgKind::kChar;
  a.str = std::string_view();  // rendered from si below
  a.si = static_cast<unsigned char>(c);
  return a;
}
inline Arg makeArg(bool b) {
  Arg a;
  a.kind = ArgKind::kBool;
  a.si = b ? 1 : 0;
  return a;
}
inline Arg makeArg(int v) { Arg a; a.kind = ArgKind::kSInt; a.si = v; return a; }
inline Arg makeArg(long v) { Arg a; a.kind = ArgKind::kSInt; a.si = v; return a; }
inline Arg makeArg(long long v) { Arg a; a.kind = ArgKind::kSInt; a.si = v; return a; }
inline Arg makeArg(unsigned int v) { Arg a; a.kind = ArgKind::kUInt; a.ui = v; return a; }
inline Arg makeArg(unsigned long v) { Arg a; a.kind = ArgKind::kUInt; a.ui = v; return a; }
inline Arg makeArg(unsigned long long v) { Arg a; a.kind = ArgKind::kUInt; a.ui = v; return a; }
inline Arg makeArg(float v) { Arg a; a.kind = ArgKind::kFloat; a.f = v; return a; }
inline Arg makeArg(double v) { Arg a; a.kind = ArgKind::kFloat; a.f = v; return a; }

/// Writes the decimal digits of v (no sign) into out, most significant first.
inline void appendUInt(std::string& out, unsigned long long v) {
  char buf[20];
  int n = 0;
  do {
    buf[n++] = static_cast<char>('0' + (v % 10));
    v /= 10;
  } while (v != 0);
  while (n > 0) out += buf[--n];
}

/// Zero-padded rendering shared by {:0W} and {:0Wx}: sign first (for
/// negatives), then zeros, then digits — std::format's layout.
inline void appendPadded(std::string& out, bool negative, const char* digits, std::size_t ndigits,
                         int width) {
  const std::size_t total = ndigits + (negative ? 1u : 0u);
  if (negative) out += '-';
  for (std::size_t i = total; i < static_cast<std::size_t>(width); ++i) out += '0';
  out.append(digits, ndigits);
}

inline void appendIntPadded(std::string& out, const Arg& a, int width, bool hex) {
  unsigned long long mag;
  bool negative = false;
  if (a.kind == ArgKind::kSInt && a.si < 0) {
    negative = true;
    mag = 0ull - static_cast<unsigned long long>(a.si);
  } else if (a.kind == ArgKind::kSInt) {
    mag = static_cast<unsigned long long>(a.si);
  } else {
    mag = a.ui;
  }
  char buf[20];
  int n = 0;
  if (hex) {
    do {
      const unsigned d = static_cast<unsigned>(mag & 0xFull);
      buf[n++] = static_cast<char>(d < 10 ? '0' + d : 'a' + (d - 10));
      mag >>= 4;
    } while (mag != 0);
  } else {
    do {
      buf[n++] = static_cast<char>('0' + (mag % 10));
      mag /= 10;
    } while (mag != 0);
  }
  // buf holds least-significant first; appendPadded wants display order.
  char disp[20];
  for (int i = 0; i < n; ++i) disp[i] = buf[n - 1 - i];
  appendPadded(out, negative, disp, static_cast<std::size_t>(n), width);
}

/// A 128-bit unsigned accumulator (hi:lo) — just wide enough to hold a
/// double's 53-bit mantissa times 10^9 (83 bits), built from 64-bit parts
/// so the fixed-point rendering below is exact on every compiler in the
/// matrix, __int128 or not.
struct U128 {
  std::uint64_t hi = 0, lo = 0;
};

inline U128 mul10(U128 v) {
  const std::uint64_t loLo = (v.lo & 0xFFFFFFFFull) * 10ull;
  const std::uint64_t loHi = (v.lo >> 32) * 10ull + (loLo >> 32);
  U128 r;
  r.lo = (loHi << 32) | (loLo & 0xFFFFFFFFull);
  r.hi = v.hi * 10ull + (loHi >> 32);
  return r;
}

inline int cmpU128(U128 a, U128 b) {
  if (a.hi != b.hi) return a.hi < b.hi ? -1 : 1;
  if (a.lo != b.lo) return a.lo < b.lo ? -1 : 1;
  return 0;
}

/// round(p / 2^s) to the nearest integer, ties to even, exactly.
inline U128 roundDivPow2(U128 p, int s) {
  if (s <= 0) return p;
  U128 q, rem;
  if (s >= 128) {
    q = U128{};
    rem = p;
  } else if (s < 64) {
    q.hi = p.hi >> s;
    q.lo = (p.lo >> s) | (p.hi << (64 - s));
    rem.lo = p.lo & ((1ull << s) - 1ull);
  } else if (s == 64) {
    q.lo = p.hi;
    rem.lo = p.lo;
  } else {
    q.lo = p.hi >> (s - 64);
    rem.hi = p.hi & ((1ull << (s - 64)) - 1ull);
    rem.lo = p.lo;
  }
  U128 half;
  if (s - 1 < 64) {
    half.lo = 1ull << (s - 1);
  } else {
    half.hi = 1ull << (s - 1 - 64);
  }
  const int cmp = cmpU128(rem, half);
  if (cmp > 0 || (cmp == 0 && (q.lo & 1ull) != 0)) {
    q.lo += 1;
    if (q.lo == 0) q.hi += 1;
  }
  return q;
}

inline void appendFixed(std::string& out, double v, int decimals) {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &v, sizeof(bits));
  const bool negative = (bits >> 63) != 0;
  const std::uint64_t expBits = (bits >> 52) & 0x7FFull;
  const std::uint64_t frac = bits & 0xFFFFFFFFFFFFFull;
  if (expBits == 0x7FFull) {  // NaN or infinity, spelled as std::format spells them
    out += negative ? "-" : "";
    out += frac != 0 ? "nan" : "inf";
    return;
  }
  // Decompose: |v| = m x 2^e exactly (subnormals: no hidden bit, fixed e).
  std::uint64_t m;
  int e;
  if (expBits == 0) {
    m = frac;
    e = -1074;
  } else {
    m = frac | (1ull << 52);
    e = static_cast<int>(expBits) - 1023 - 52;
  }
  // scaled = m x 10^decimals, exact, in 128 bits; then fold the 2^e in.
  U128 p;
  p.lo = m;
  for (int i = 0; i < decimals; ++i) p = mul10(p);
  U128 rounded128;
  bool fits = true;
  if (e >= 0) {
    // scaled = p x 2^e exactly (already an integer; no rounding). It is
    // in the proven domain only if the whole result fits in 64 bits.
    if (e >= 64) {
      rounded128 = U128{};
      if (p.hi != 0 || p.lo != 0) fits = false;  // nonzero: beyond 2^64
    } else if (e == 0) {
      rounded128 = p;
      if (rounded128.hi != 0) fits = false;
    } else {
      rounded128.hi = (p.hi << e) | (p.lo >> (64 - e));
      rounded128.lo = p.lo << e;
      if (rounded128.hi != 0) fits = false;
    }
  } else {
    rounded128 = roundDivPow2(p, -e);
    if (rounded128.hi != 0) fits = false;
  }
  unsigned long long rounded;
  if (fits) {
    rounded = rounded128.lo;
  } else {  // outside the proven domain: still render, last digit unguaranteed
    const double av = negative ? -v : v;
    double scale = 1.0;
    for (int i = 0; i < decimals; ++i) scale *= 10.0;
    rounded = static_cast<unsigned long long>(av * scale);
  }
  // Split into integer and fraction digit runs.
  char digits[24];
  int nd = 0;
  unsigned long long r = rounded;
  do {
    digits[nd++] = static_cast<char>('0' + (r % 10));
    r /= 10;
  } while (r != 0);
  if (negative) out += '-';
  if (decimals == 0) {
    for (int i = nd - 1; i >= 0; --i) out += digits[i];
    return;
  }
  // Integer part: digits above the last `decimals`, or a single 0.
  if (nd > decimals) {
    for (int i = nd - 1; i >= decimals; --i) out += digits[i];
  } else {
    out += '0';
  }
  out += '.';
  for (int i = decimals - 1; i >= 0; --i) out += i < nd ? digits[i] : '0';
}

inline void appendPlain(std::string& out, const Arg& a) {
  switch (a.kind) {
    case ArgKind::kStr: out.append(a.str); return;
    case ArgKind::kChar: out += static_cast<char>(a.si); return;
    case ArgKind::kBool: out += a.si ? "true" : "false"; return;
    case ArgKind::kSInt:
      if (a.si < 0) {
        out += '-';
        appendUInt(out, 0ull - static_cast<unsigned long long>(a.si));
      } else {
        appendUInt(out, static_cast<unsigned long long>(a.si));
      }
      return;
    case ArgKind::kUInt: appendUInt(out, a.ui); return;
    case ArgKind::kFloat:
      // A plain {} on a floating argument is outside the supported
      // surface (see the contract): render the loud marker, never a
      // silently wrong number.
      out += "{float-without-spec}";
      return;
  }
}

inline void appendArg(std::string& out, const Arg& a, std::string_view spec) {
  if (spec.empty()) {
    appendPlain(out, a);
    return;
  }
  // spec includes the leading ':'.
  if (spec.size() >= 4 && spec[1] == '.' && spec[spec.size() - 1] == 'f') {
    int decimals = 0;
    bool ok = true;
    for (std::size_t i = 2; i + 1 < spec.size(); ++i) {
      if (spec[i] < '0' || spec[i] > '9') { ok = false; break; }
      decimals = decimals * 10 + (spec[i] - '0');
    }
    if (ok && a.kind == ArgKind::kFloat && decimals <= 9) {
      appendFixed(out, a.f, decimals);
      return;
    }
  } else if (spec.size() >= 3 && spec[1] == '0') {
    int width = 0;
    std::size_t i = 2;
    bool digitsOk = false;
    while (i < spec.size() && spec[i] >= '0' && spec[i] <= '9') {
      width = width * 10 + (spec[i] - '0');
      ++i;
      digitsOk = true;
    }
    const bool hex = i < spec.size() && spec[i] == 'x';
    if (digitsOk && (i == spec.size() || (hex && i + 1 == spec.size())) &&
        (a.kind == ArgKind::kSInt || a.kind == ArgKind::kUInt)) {
      appendIntPadded(out, a, width, hex);
      return;
    }
  } else if (spec == ":x" && (a.kind == ArgKind::kSInt || a.kind == ArgKind::kUInt)) {
    appendIntPadded(out, a, 0, true);
    return;
  }
  // Outside the supported surface: emit the field literally (contract).
  out += '{';
  out.append(spec);
  out += '}';
}

}  // namespace format_detail

/// std::format's used subset, in house terms — see the header contract.
/// Floating arguments belong only under {:.Nf} specs; under a plain {}
/// they render the loud "{float-without-spec}" marker (see appendPlain),
/// and the differential test covers every spec shape the tree uses.
template <class... Args>
std::string format(std::string_view fmt, Args&&... args) {
  const format_detail::Arg argv[] = {format_detail::makeArg(args)...};
  constexpr std::size_t kArgCount = sizeof...(Args);
  std::string out;
  out.reserve(fmt.size() + 32);
  std::size_t next = 0;
  for (std::size_t i = 0; i < fmt.size();) {
    const char c = fmt[i];
    if (c == '{' && i + 1 < fmt.size() && fmt[i + 1] == '{') {
      out += '{';
      i += 2;
      continue;
    }
    if (c == '}' && i + 1 < fmt.size() && fmt[i + 1] == '}') {
      out += '}';
      i += 2;
      continue;
    }
    if (c != '{') {
      out += c;
      ++i;
      continue;
    }
    const std::size_t close = fmt.find('}', i);
    if (close == std::string_view::npos) {  // unterminated: literal, per contract
      out.append(fmt.substr(i));
      break;
    }
    const std::string_view spec = fmt.substr(i + 1, close - i - 1);
    if (next < kArgCount) {
      format_detail::appendArg(out, argv[next], spec);
    } else {  // more fields than arguments: emit literally (contract)
      out.append(fmt.substr(i, close - i + 1));
    }
    ++next;
    i = close + 1;
  }
  return out;
}

}  // namespace litholattice
