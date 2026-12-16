// eraseIf — the in-house replacement for std::erase_if (C++20), for every
// container the tree uses it on (std::vector, std::map, std::unordered_map,
// std::set, std::string, std::deque, std::list).
//
// Why (JD's ruling, 2026-12-15): std::erase_if is a C++20 facility whose
// existence in a translation unit silently pins the language level and the
// vendor library together. The operation itself is one loop, spelled here
// once: walk, erase-where-predicate, count. Semantics are value-exact with
// std::erase_if — same elements removed, same relative order of the
// survivors (the loop never reorders), same return (the number erased) —
// and the differential test (tools/nostd_diff_test.cpp) pins that against
// the vendor original on every container shape the tree uses. The loop
// relies on the C++11-and-later guarantee that associative and sequence
// erase() both return the iterator following the erased element, which
// every library in the tree's matrix honors.
#pragma once
#include <cstddef>

namespace litholattice {

template <class Container, class Pred>
std::size_t eraseIf(Container& c, Pred pred) {
  std::size_t removed = 0;
  for (auto it = c.begin(); it != c.end();) {
    if (pred(*it)) {
      it = c.erase(it);
      ++removed;
    } else {
      ++it;
    }
  }
  return removed;
}

}  // namespace litholattice
