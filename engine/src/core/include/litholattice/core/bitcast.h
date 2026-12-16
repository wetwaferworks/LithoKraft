// bitCast, Endian, byteSwap — the in-house replacements for std::bit_cast,
// std::endian and the byte-swap intrinsics, for the serialization and
// protocol code that will need them as the removal campaign reaches
// storage and net (census: zero call sites in engine/game today — these
// exist only inside LithoRoot so far — so this header is foundation laid
// ahead of its stage, minimal on purpose).
//
// House rules, same as core/bitops.h: portable C++ is the canonical form;
// a value-preserving spelling of the operation it names; the pun goes
// through memcpy, never a pointer cast (the strict-aliasing lesson
// recorded in core/math.h). The differential test
// (tools/nostd_diff_test.cpp) pins bitCast against std::bit_cast and
// hostEndian() against std::endian on the build host.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace litholattice {

/// Reinterpret the bits of `from` as a To of the same size — std::bit_cast
/// with the memcpy spelling the house already uses for float puns.
template <class To, class From>
To bitCast(const From& from) {
  static_assert(sizeof(To) == sizeof(From), "bitCast needs equal sizes");
  To to;
  std::memcpy(&to, &from, sizeof(To));
  return to;
}

enum class Endian { Little, Big };

/// The host's byte order, asked at run time from the bytes themselves —
/// no compiler macro is trusted to speak for the machine.
inline Endian hostEndian() {
  const std::uint32_t probe = 0x01020304u;
  std::uint8_t first = 0;
  std::memcpy(&first, &probe, 1);
  return first == 0x04 ? Endian::Little : Endian::Big;
}
inline bool hostIsLittleEndian() { return hostEndian() == Endian::Little; }

/// Byte swaps, portable shift form (every compiler in the matrix lowers
/// this idiom to a single bswap; the portable form is the contract).
constexpr std::uint16_t byteSwap(std::uint16_t v) {
  return static_cast<std::uint16_t>((v << 8) | (v >> 8));
}
constexpr std::uint32_t byteSwap(std::uint32_t v) {
  return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) | ((v & 0x00FF0000u) >> 8) |
         ((v & 0xFF000000u) >> 24);
}
constexpr std::uint64_t byteSwap(std::uint64_t v) {
  return ((v & 0x00000000000000FFull) << 56) | ((v & 0x000000000000FF00ull) << 40) |
         ((v & 0x0000000000FF0000ull) << 24) | ((v & 0x00000000FF000000ull) << 8) |
         ((v & 0x000000FF00000000ull) >> 8) | ((v & 0x0000FF0000000000ull) >> 24) |
         ((v & 0x00FF000000000000ull) >> 40) | ((v & 0xFF00000000000000ull) >> 56);
}

}  // namespace litholattice
