// View<T> — the house non-owning contiguous view; the in-house replacement
// for std::span<T> (dynamic extent) in engine and game code.
//
// Why this exists (JD's ruling, 2026-12-15): the code is not supposed to be
// using the standard library. A vendor std::span is only a pointer and a
// size, so its NUMBERS cannot vary — but it sits in the public APIs of
// determinism-critical code (procgen's noise batch surface first), and the
// house rule is that the surface the deterministic code is written against
// is ours, defined once in the build environment, exactly like
// core/bitops.h did for bit math. On the wasm target the same role is
// already played by LithoRoot; this header is the native-side equivalent,
// with semantics spelled out here instead of inherited from a vendor.
//
// Contract:
// - VALUE-EXACT with the std::span uses it replaces: same elements, same
//   order, same unchecked operator[] semantics (an out-of-range index is
//   the same bug it was with std::span — this type adds no checks and no
//   cost; it is two words, trivially copyable, and never allocates).
// - Dynamic extent only. No fixed-extent View<T, N> exists because no call
//   site in the tree uses one (census, docs/NOSTD-CENSUS-2026-12-15.md);
//   add it when a real site needs it, not before.
// - Construction mirrors the std::span constructions the tree uses:
//   (pointer, count), (pointer, pointer), C array, any contiguous range
//   with data()/size() (std::vector, std::array, std::string for bytes,
//   another View), and the converting View<U> -> View<T> where U* converts
//   to T* (e.g. View<float> -> View<const float>).
// - Adopted only where the differential test against std::span passes
//   (tools/nostd_diff_test.cpp), per the bitops.h adoption rule.
#pragma once
#include <cstddef>
#include <cstdint>

namespace litholattice {

template <class T>
class View {
 public:
  using element_type = T;
  using size_type = std::size_t;
  using difference_type = std::ptrdiff_t;
  using pointer = T*;
  using reference = T&;
  using iterator = T*;
  using const_iterator = const T*;

  constexpr View() noexcept : ptr_(nullptr), size_(0) {}
  constexpr View(T* ptr, std::size_t size) noexcept : ptr_(ptr), size_(size) {}
  constexpr View(T* first, T* last) noexcept
      : ptr_(first), size_(static_cast<std::size_t>(last - first)) {}

  /// C array (the lithoPresets2D table is the first user). For View<const T>
  /// the element type already carries the const, so one overload serves both.
  template <std::size_t N>
  constexpr View(T (&arr)[N]) noexcept : ptr_(arr), size_(N) {}

  /// Converting view: View<float> -> View<const float>, never the reverse.
  template <class U>
  constexpr View(const View<U>& other) noexcept : ptr_(other.data()), size_(other.size()) {}

  /// Any contiguous range with data()/size() whose element pointer converts
  /// to T* (std::vector<T>, std::array<T, N>, std::span<T> during staged
  /// conversions, std::string for byte views). Two overloads, mirroring
  /// std::span: a mutable range yields a mutable view, a const range (or a
  /// const element type) a const one; rvalues are refused, as with
  /// std::span, so a view never dangles off a temporary. Deliberately
  /// unconstrained beyond that, like the pre-concepts std::span: a misuse
  /// fails here, in this header, at compile time.
  template <class Range>
  constexpr View(Range& range) noexcept : ptr_(range.data()), size_(range.size()) {}
  template <class Range>
  constexpr View(const Range& range) noexcept : ptr_(range.data()), size_(range.size()) {}

  constexpr T* data() const noexcept { return ptr_; }
  constexpr std::size_t size() const noexcept { return size_; }
  constexpr std::size_t sizeBytes() const noexcept { return size_ * sizeof(T); }
  constexpr bool empty() const noexcept { return size_ == 0; }

  /// Unchecked, exactly like std::span::operator[].
  constexpr T& operator[](std::size_t i) const noexcept { return ptr_[i]; }
  constexpr T& front() const noexcept { return ptr_[0]; }
  constexpr T& back() const noexcept { return ptr_[size_ - 1]; }

  constexpr T* begin() const noexcept { return ptr_; }
  constexpr T* end() const noexcept { return ptr_ + size_; }

  /// Precondition (std::span's own): offset <= size(), offset + count <= size().
  constexpr View subview(std::size_t offset, std::size_t count) const noexcept {
    return View(ptr_ + offset, count);
  }
  constexpr View first(std::size_t count) const noexcept { return View(ptr_, count); }
  constexpr View last(std::size_t count) const noexcept {
    return View(ptr_ + (size_ - count), count);
  }

 private:
  T* ptr_;
  std::size_t size_;
};

/// Byte view of a View's storage (the std::span::as_bytes use, when a site
/// needs it spelled in house terms). Read-only: writable byte views of
/// typed data are a serialization decision, made per call site, not here.
template <class T>
inline View<const std::uint8_t> asBytes(View<T> v) noexcept {
  return View<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(v.data()), v.sizeBytes());
}

}  // namespace litholattice
