// nostd_smoke17.cpp — proves the stage-1 house headers use nothing past
// C++17 (JD's doctrine standard), even though the tree still compiles as
// C++20 today. Syntax/use check only:
//   g++ -fsyntax-only -std=c++17 -I engine/src/core/include tools/nostd_smoke17.cpp
// (The differential test itself needs -std=c++20 because the vendor
// originals it compares against are C++20 facilities.)
#include <string>
#include <vector>

#include "litholattice/core/bitcast.h"
#include "litholattice/core/constants.h"
#include "litholattice/core/erase.h"
#include "litholattice/core/format.h"
#include "litholattice/core/numeric.h"
#include "litholattice/core/view.h"

int main() {
  std::vector<float> v{1.f, 2.f, 3.f};
  litholattice::View<float> view(v);
  litholattice::View<const float> cview = view;
  const double p = litholattice::constants::pi + litholattice::constants::pi_v<float>;
  std::vector<int> ints{1, 2, 3, 4};
  const std::size_t removed = litholattice::eraseIf(ints, [](int x) { return x % 2 == 0; });
  const std::string s = litholattice::format("{} {:04x} {:.1f}", "x", 0x2b, 440.0);
  const std::uint32_t bits = litholattice::bitCast<std::uint32_t>(1.5f);
  const double mid = litholattice::midpoint(1.0, 3.0);
  const double lp = litholattice::lerp(0.0, 10.0, 0.5);
  const bool little = litholattice::hostIsLittleEndian();
  return (view.size() == 3 && cview[0] == 1.f && p > 6.0 && removed == 2 && !s.empty() &&
          bits != 0 && mid == 2.0 && lp == 5.0 && little) ? 0 : 1;
}
