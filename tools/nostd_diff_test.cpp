// nostd_diff_test.cpp — stage-1 differential proof for the stdlib removal
// campaign (JD's ruling 2026-12-15: the code is not supposed to be using
// the standard library; in-house facilities are adopted only where they
// are proven value-exact against the vendor originals, the bitops.h rule).
//
// Standalone (NOT wired into CMake/ctest, so the baseline test counts do
// not move). Build and run:
//   g++ -O2 -std=c++20 -I engine/src/core/include \
//       tools/nostd_diff_test.cpp -o /tmp/nostd_diff_test && /tmp/nostd_diff_test
// (-std=c++20 because the VENDOR originals under comparison — std::span,
// std::format, std::numbers, std::erase_if, std::bit_cast, std::lerp,
// std::midpoint — are C++20 facilities. The house headers themselves use
// nothing past C++17; that is checked separately:
//   g++ -fsyntax-only -std=c++17 -I engine/src/core/include tools/nostd_smoke17.cpp)
//
// Method: fixed-seed splitmix64 PRNG (reproducible), randomized inputs
// plus hand-picked edges, byte/value-identical outputs required. Any
// mismatch prints FAIL with the offending values and the run exits 1.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <format>
#include <list>
#include <map>
#include <numbers>
#include <numeric>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "litholattice/core/bitcast.h"
#include "litholattice/core/constants.h"
#include "litholattice/core/erase.h"
#include "litholattice/core/format.h"
#include "litholattice/core/numeric.h"
#include "litholattice/core/view.h"

static int g_fail = 0;
static long long g_checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++g_checks;                                                         \
    if (!(cond)) {                                                      \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
      ++g_fail;                                                         \
    }                                                                   \
  } while (0)

static uint64_t g_rng = 0x123456789abcdef0ull;
static uint64_t rnd64() {  // splitmix64, the procgen house mixer
  uint64_t z = (g_rng += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double rndDouble(double lo, double hi) {  // uniform in [lo, hi)
  const double u = (rnd64() >> 11) * (1.0 / 9007199254740992.0);
  return lo + u * (hi - lo);
}
static float rndFloat(float lo, float hi) { return static_cast<float>(rndDouble(lo, hi)); }

static bool bitEq(double a, double b) {
  uint64_t x, y;
  std::memcpy(&x, &a, 8);
  std::memcpy(&y, &b, 8);
  return x == y;
}
static bool bitEq(float a, float b) {
  uint32_t x, y;
  std::memcpy(&x, &a, 4);
  std::memcpy(&y, &b, 4);
  return x == y;
}
static bool bitEq(long double a, long double b) {
  // Value equality at full 80-bit precision plus the sign: for the finite
  // constants compared here that is bit equality of the payload (the
  // object padding bytes are not part of the value and are not compared).
  return a == b && std::signbit(a) == std::signbit(b);
}

// ---------------------------------------------------------------- View
static void testView() {
  std::vector<float> v{1.f, 2.f, 3.f, 4.f, 5.f};
  std::span<float> ss(v);
  litholattice::View<float> hv(v);
  CHECK(hv.data() == ss.data());
  CHECK(hv.size() == ss.size());
  CHECK(hv.sizeBytes() == ss.size_bytes());
  for (size_t i = 0; i < v.size(); ++i) CHECK(hv[i] == ss[i]);
  hv[2] = 30.f;
  CHECK(ss[2] == 30.f);  // same storage, no copy
  CHECK(hv.front() == ss.front() && hv.back() == ss.back());
  CHECK(hv.subview(1, 3).size() == ss.subspan(1, 3).size());
  CHECK(hv.subview(1, 3)[0] == ss.subspan(1, 3)[0]);
  CHECK(hv.first(2)[1] == ss.first(2)[1]);
  CHECK(hv.last(2)[0] == ss.last(2)[0]);
  std::fill(hv.begin(), hv.end(), 7.f);
  CHECK(v[0] == 7.f && v[4] == 7.f);

  const std::vector<float>& cv = v;
  litholattice::View<const float> hc(cv);  // container ctor, const element
  std::span<const float> sc(cv);
  CHECK(hc.size() == sc.size() && hc[3] == sc[3]);
  litholattice::View<const float> hconv = hv;  // View<float> -> View<const float>
  CHECK(hconv.data() == hv.data() && hconv.size() == hv.size());

  static const int kArr[4] = {10, 20, 30, 40};
  litholattice::View<const int> ha(kArr);
  std::span<const int> sa(kArr);
  CHECK(ha.size() == sa.size() && ha[2] == sa[2]);

  litholattice::View<float> empty;
  CHECK(empty.empty() && empty.size() == 0 && empty.data() == nullptr);

  float raw[3] = {1.f, 2.f, 3.f};
  litholattice::View<float> hp(raw, raw + 3);
  CHECK(hp.size() == 3 && hp[2] == 3.f);

  auto bytes = litholattice::asBytes(hv);
  auto sbytes = std::as_bytes(ss);
  CHECK(bytes.size() == sbytes.size());
  CHECK(std::memcmp(bytes.data(), sbytes.data(), bytes.size()) == 0);
}

// ------------------------------------------------------------- constants
static void testConstants() {
  CHECK(bitEq(litholattice::constants::pi, std::numbers::pi));
  CHECK(bitEq(litholattice::constants::pi_v<double>, std::numbers::pi_v<double>));
  CHECK(bitEq(litholattice::constants::pi_v<float>, std::numbers::pi_v<float>));
  CHECK(bitEq(litholattice::constants::pi_v<long double>, std::numbers::pi_v<long double>));
}

// -------------------------------------------------------------- eraseIf
template <class C>
static bool sameContents(const C& a, const C& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}
static void testEraseIf() {
  for (int trial = 0; trial < 200; ++trial) {
    const int n = int(rnd64() % 40);
    std::vector<int> base;
    for (int i = 0; i < n; ++i) base.push_back(int(rnd64() % 12));
    auto pred = [](int x) { return x % 3 == 0; };
    {
      std::vector<int> a = base, b = base;
      const auto ra = std::erase_if(a, pred);
      const auto rb = litholattice::eraseIf(b, pred);
      CHECK(ra == rb && sameContents(a, b));
    }
    {
      std::deque<int> a(base.begin(), base.end()), b(base.begin(), base.end());
      CHECK(std::erase_if(a, pred) == litholattice::eraseIf(b, pred) && sameContents(a, b));
    }
    {
      std::list<int> a(base.begin(), base.end()), b(base.begin(), base.end());
      CHECK(std::erase_if(a, pred) == litholattice::eraseIf(b, pred) && sameContents(a, b));
    }
    {
      std::set<int> a(base.begin(), base.end()), b(base.begin(), base.end());
      CHECK(std::erase_if(a, pred) == litholattice::eraseIf(b, pred) && sameContents(a, b));
    }
    {
      std::map<int, int> a, b;
      for (int x : base) { a[x] = x * 2; b[x] = x * 2; }
      auto mpred = [](const std::pair<const int, int>& kv) { return kv.first % 3 == 0; };
      CHECK(std::erase_if(a, mpred) == litholattice::eraseIf(b, mpred) && sameContents(a, b));
    }
    {
      std::unordered_map<int, int> a, b;
      for (int x : base) { a[x] = x * 2; b[x] = x * 2; }
      auto mpred = [](const std::pair<const int, int>& kv) { return kv.first % 3 == 0; };
      const auto ra = std::erase_if(a, mpred);
      const auto rb = litholattice::eraseIf(b, mpred);
      bool same = ra == rb && a.size() == b.size();
      for (const auto& kv : a) {
        auto it = b.find(kv.first);
        if (it == b.end() || it->second != kv.second) same = false;
      }
      CHECK(same);
    }
    {
      std::string a = "a0b11c222d", b = a;
      auto spred = [](char c) { return c >= '0' && c <= '9'; };
      CHECK(std::erase_if(a, spred) == litholattice::eraseIf(b, spred) && a == b);
    }
  }
}

// --------------------------------------------------------------- format
static void checkFmtEq(const std::string& house, const std::string& vendor, const char* what) {
  ++g_checks;
  if (house != vendor) {
    std::printf("FAIL format %s: house=\"%s\" vendor=\"%s\"\n", what, house.c_str(), vendor.c_str());
    ++g_fail;
  }
}
static void testFormat() {
  // The tree's real describe() shapes (copied from the call sites).
  checkFmtEq(litholattice::format("{} | delay {} ticks (setting {}/{}) | out {} | facing {}",
                                  "Repeator", 3, 2, 4, 15, "north"),
             std::format("{} | delay {} ticks (setting {}/{}) | out {} | facing {}", "Repeator", 3,
                         2, 4, 15, "north"),
             "describe repeator");
  checkFmtEq(litholattice::format("#{} @{},{},{} state 0x{:04x} [value {} facing {} aux {} on {}]",
                                  "Stone", -3, 64, 120, 0x1a2b, 9, "up", 2, true),
             std::format("#{} @{},{},{} state 0x{:04x} [value {} facing {} aux {} on {}]", "Stone",
                         -3, 64, 120, 0x1a2b, 9, "up", 2, true),
             "signal dump");
  checkFmtEq(litholattice::format("hist 0x{:02x} timer {} histHi 0x{:04x}", 0xab, 7, 0x5),
             std::format("hist 0x{:02x} timer {} histHi 0x{:04x}", 0xab, 7, 0x5), "hex fields");
  checkFmtEq(litholattice::format("{{{}}} and {}", "x", 42),
             std::format("{{{}}} and {}", "x", 42), "escapes");
  checkFmtEq(litholattice::format("{}", std::string_view("sv")), std::format("{}", std::string_view("sv")), "string_view");
  checkFmtEq(litholattice::format("{}", 'c'), std::format("{}", 'c'), "char");
  checkFmtEq(litholattice::format("{} {}", true, false), std::format("{} {}", true, false), "bool");

  // Integers: edges and randoms, plain and padded.
  const long long edges[] = {0, 1, -1, 9, 10, -10, 255, 256, -255,
                             9223372036854775807ll, (-9223372036854775807ll - 1)};
  for (long long v : edges) {
    checkFmtEq(litholattice::format("{}", v), std::format("{}", v), "int edge");
    checkFmtEq(litholattice::format("{:04x}", v), std::format("{:04x}", v), "hex edge");
    checkFmtEq(litholattice::format("{:02x}", v), std::format("{:02x}", v), "hex2 edge");
    checkFmtEq(litholattice::format("{:04}", v), std::format("{:04}", v), "pad edge");
  }
  const unsigned long long uedges[] = {0, 1, 15, 16, 255, 4095, 18446744073709551615ull};
  for (unsigned long long v : uedges) {
    checkFmtEq(litholattice::format("{}", v), std::format("{}", v), "uint edge");
    checkFmtEq(litholattice::format("{:04x}", v), std::format("{:04x}", v), "uhex edge");
  }
  for (int i = 0; i < 20000; ++i) {
    const long long v = static_cast<long long>(rnd64());
    checkFmtEq(litholattice::format("{}", v), std::format("{}", v), "int rnd");
    const int w = int(rnd64() % 100000) - 50000;
    checkFmtEq(litholattice::format("{:04x}", w), std::format("{:04x}", w), "hex rnd");
    checkFmtEq(litholattice::format("{:02x}", w), std::format("{:02x}", w), "hex2 rnd");
  }

  // {:.1f}: the tree's one float site is noteFrequency (double, MIDI 0..127),
  // plus a wide randomized sweep and the exact tie cases.
  for (int note = 0; note <= 127; ++note) {
    const double f = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    checkFmtEq(litholattice::format("{:.1f}", f), std::format("{:.1f}", f), "note freq");
  }
  const double ties[] = {0.25, 0.75, 1.25, 2.25, 0.05, 0.15, 0.35, 0.45, 2.675, -0.25, -0.75,
                         -2.675, 0.0, -0.0, 0.5, 1.5, 2.5, 3.5, -0.5, 123456.25};
  for (double v : ties) {
    checkFmtEq(litholattice::format("{:.1f}", v), std::format("{:.1f}", v), "tie 1f");
    checkFmtEq(litholattice::format("{:.2f}", v), std::format("{:.2f}", v), "tie 2f");
    checkFmtEq(litholattice::format("{:.0f}", v), std::format("{:.0f}", v), "tie 0f");
  }
  for (int i = 0; i < 100000; ++i) {
    const double v = rndDouble(-20000.0, 20000.0);
    checkFmtEq(litholattice::format("{:.1f}", v), std::format("{:.1f}", v), "rnd 1f");
    const float fv = rndFloat(-20000.f, 20000.f);
    checkFmtEq(litholattice::format("{:.1f}", fv), std::format("{:.1f}", fv), "rnd 1f float");
  }
  for (int i = 0; i < 30000; ++i) {
    const double v = rndDouble(-1000.0, 1000.0);
    checkFmtEq(litholattice::format("{:.2f}", v), std::format("{:.2f}", v), "rnd 2f");
    checkFmtEq(litholattice::format("{:.3f}", v), std::format("{:.3f}", v), "rnd 3f");
    const double big = rndDouble(-1e12, 1e12);
    checkFmtEq(litholattice::format("{:.1f}", big), std::format("{:.1f}", big), "big 1f");
    const double tiny = rndDouble(-1e-6, 1e-6);
    checkFmtEq(litholattice::format("{:.3f}", tiny), std::format("{:.3f}", tiny), "tiny 3f");
  }
  checkFmtEq(litholattice::format("{:.1f}", std::numeric_limits<double>::quiet_NaN()),
             std::format("{:.1f}", std::numeric_limits<double>::quiet_NaN()), "nan");
  checkFmtEq(litholattice::format("{:.1f}", std::numeric_limits<double>::infinity()),
             std::format("{:.1f}", std::numeric_limits<double>::infinity()), "inf");
  checkFmtEq(litholattice::format("{:.1f}", -std::numeric_limits<double>::infinity()),
             std::format("{:.1f}", -std::numeric_limits<double>::infinity()), "-inf");
}

// -------------------------------------------------------------- bitcast
static void testBitcast() {
  for (int i = 0; i < 20000; ++i) {
    const uint32_t u = static_cast<uint32_t>(rnd64());
    float f;
    std::memcpy(&f, &u, 4);
    CHECK(bitEq(litholattice::bitCast<float>(u), std::bit_cast<float>(u)));
    CHECK(litholattice::bitCast<uint32_t>(f) == std::bit_cast<uint32_t>(f));
    const uint64_t w = rnd64();
    double d;
    std::memcpy(&d, &w, 8);
    CHECK(bitEq(litholattice::bitCast<double>(w), std::bit_cast<double>(w)));
    CHECK(litholattice::bitCast<uint64_t>(d) == std::bit_cast<uint64_t>(d));
    CHECK(litholattice::byteSwap(static_cast<uint16_t>(u)) == __builtin_bswap16(static_cast<uint16_t>(u)));
    CHECK(litholattice::byteSwap(static_cast<uint32_t>(u)) == __builtin_bswap32(static_cast<uint32_t>(u)));
    CHECK(litholattice::byteSwap(w) == __builtin_bswap64(w));
  }
  const bool vendorLittle = std::endian::native == std::endian::little;
  CHECK(litholattice::hostIsLittleEndian() == vendorLittle);
}

// --------------------------------------------------------- lerp/midpoint
static void testNumeric() {
  for (int i = 0; i < 50000; ++i) {
    const double a = rndDouble(-1e6, 1e6), b = rndDouble(-1e6, 1e6), t = rndDouble(-2.0, 3.0);
    const double house = litholattice::lerp(a, b, t), vendor = std::lerp(a, b, t);
    ++g_checks;
    if (!bitEq(house, vendor)) {
      std::printf("FAIL lerp(%g, %g, %g): house=%g vendor=%g\n", a, b, t, house, vendor);
      ++g_fail;
    }
    const float af = static_cast<float>(a), bf = static_cast<float>(b), tf = static_cast<float>(t);
    CHECK(bitEq(litholattice::lerp(af, bf, tf), std::lerp(af, bf, tf)));
  }
  const double pairs[][2] = {{0.0, 0.0}, {1.0, 3.0}, {-1.0, 1.0}, {1e308, 1e308},
                             {-1e308, -1e308}, {1e308, -1e308}, {5.0, -7.0}, {0.1, 0.2}};
  for (const auto& p : pairs) CHECK(bitEq(litholattice::midpoint(p[0], p[1]), std::midpoint(p[0], p[1])));
  for (int i = 0; i < 20000; ++i) {
    const double a = rndDouble(-1e9, 1e9), b = rndDouble(-1e9, 1e9);
    CHECK(bitEq(litholattice::midpoint(a, b), std::midpoint(a, b)));
    const int32_t x = static_cast<int32_t>(rnd64()), y = static_cast<int32_t>(rnd64());
    CHECK(litholattice::midpoint(x, y) == std::midpoint(x, y));
    const int64_t xw = static_cast<int64_t>(rnd64()), yw = static_cast<int64_t>(rnd64());
    CHECK(litholattice::midpoint(xw, yw) == std::midpoint(xw, yw));
    const uint32_t xu = static_cast<uint32_t>(rnd64()), yu = static_cast<uint32_t>(rnd64());
    CHECK(litholattice::midpoint(xu, yu) == std::midpoint(xu, yu));
  }
  const int32_t iedges[][2] = {{INT32_MIN, INT32_MAX}, {INT32_MIN, INT32_MIN}, {INT32_MAX, INT32_MAX},
                               {-5, 4}, {4, -5}, {-5, -4}, {5, 4}, {0, -1}, {-1, 0}};
  for (const auto& p : iedges) CHECK(litholattice::midpoint(p[0], p[1]) == std::midpoint(p[0], p[1]));
}

int main() {
  testView();
  testConstants();
  testEraseIf();
  testFormat();
  testBitcast();
  testNumeric();
  std::printf("nostd_diff_test: %lld checks, %d failures\n", g_checks, g_fail);
  return g_fail == 0 ? 0 : 1;
}
