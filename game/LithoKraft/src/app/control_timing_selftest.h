// L6 (JD 2026-12-12): input / placement timing is independent of frame rate and V-sync. Simulates the main loop with the REAL
// ControlPacer and repeatDue (control_timing.h) against a model render thread at 30 / 60 / 144 / 500 fps, V-sync on and off
// (on = frames end on the display's vblank grid, off = free running), with scripted input: Break and Place held 100 ms..1650 ms
// (repeat 250 / 200 ms), ten 5 ms taps (one action per press edge, never twice). No sim state, so the sim determinism hash lines
// are untouched. Header-only; selftest.cpp calls runControlTimingSelfTest(check).
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "lithokraft/game/control_timing.h"

namespace lithokraft {

struct ControlSimResult {
  std::vector<int64_t> brk, plc, tap;  // fire times (ns)
  int presents = 0;
};

inline ControlSimResult simulateControls(int fps, bool vsync, bool decoupled, int64_t phaseNs) {
  using ns = std::chrono::nanoseconds;
  constexpr int64_t kMs = 1000000, kUs = 1000, kEnd = 3300 * kMs, kCost = 300 * kUs;  // 300 us of game work per iteration
  const int64_t P = 1000000000LL / fps;
  const ControlClock::time_point base = ControlClock::time_point{} + std::chrono::seconds(10);
  auto tp = [&](int64_t t) { return base + ns(t); };
  struct Ev { int64_t t; int act; bool down; };  // act 0 Break, 1 Place, 2 tap
  std::vector<Ev> evs;
  evs.push_back({100 * kMs, 0, true}); evs.push_back({1650 * kMs, 0, false});
  evs.push_back({100 * kMs, 1, true}); evs.push_back({1650 * kMs, 1, false});
  for (int k = 0; k < 10; ++k) { evs.push_back({2000 * kMs + k * 100 * kMs + 7 * kMs, 2, true}); evs.push_back({2000 * kMs + k * 100 * kMs + 12 * kMs, 2, false}); }
  std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
  size_t ei = 0;
  bool held[3] = {false, false, false};
  ControlClock::time_point lastB = tp(-10000 * kMs), lastP = tp(-10000 * kMs);
  ControlPacer pacer;
  // model render thread: one frame in flight, one job slot (jobs.pending() until the render side takes it)
  bool inFlight = false, pending = false; int64_t frameEnd = 0;
  auto frameEndFor = [&](int64_t start) {
    if (!vsync) return start + P;                                    // free running: one frame takes 1/fps
    const int64_t earliest = start + kMs;                            // record + submit
    const int64_t k = (earliest - phaseNs + P - 1) / P;              // next vblank at or after it
    return phaseNs + k * P;
  };
  auto advance = [&](int64_t t) {
    while (inFlight && frameEnd <= t) {
      const int64_t e = frameEnd; inFlight = false;
      if (pending) { pending = false; inFlight = true; frameEnd = frameEndFor(e); }
    }
  };
  ControlSimResult r;
  int64_t t = 0;
  while (t < kEnd) {
    advance(t);
    const int64_t iterStart = t;
    bool edge[3] = {false, false, false};
    while (ei < evs.size() && evs[ei].t <= t) { if (evs[ei].down) edge[evs[ei].act] = true; held[evs[ei].act] = evs[ei].down; ++ei; }
    const auto now = tp(t);
    if (edge[0] || (held[0] && repeatDue(now, lastB, 250))) { r.brk.push_back(t); lastB = now; }
    if (edge[1] || (held[1] && repeatDue(now, lastP, 200))) { r.plc.push_back(t); lastP = now; }
    if (edge[2]) r.tap.push_back(t);
    const bool taken = !pending;
    if (decoupled) {
      if (pacer.shouldSubmit(taken, now)) {
        if (!inFlight) { inFlight = true; frameEnd = frameEndFor(t); } else pending = true;
        pacer.noteSubmit(now); ++r.presents;
        t += kCost;
      } else {
        t += kCost;
        t += pacer.sleepFor(now, tp(t)).count();
      }
    } else {  // the old loop: submit, then wait until the render side has taken it; one pass per present
      if (!inFlight) { inFlight = true; frameEnd = frameEndFor(t); } else pending = true;
      ++r.presents;
      t += kCost;
      while (pending && t < kEnd) { t += 100 * kUs; advance(t); }
    }
  }
  return r;
}

template <class Check>
void runControlTimingSelfTest(Check&& check) {
  constexpr int64_t kMs = 1000000;
  struct Cfg { int fps; bool vsync; };
  const Cfg cfgs[8] = {{30, true}, {30, false}, {60, true}, {60, false}, {144, true}, {144, false}, {500, true}, {500, false}};
  const int64_t phases[3] = {0, 3 * kMs, 11 * kMs};  // vblank phase against the control clock
  bool counts = true, latency = true, windows = true, taps = true, starved = false;
  int64_t worstLat = 0, worstWin250 = 0, worstWin200 = 0;
  size_t refB = 0, refP = 0;
  for (const Cfg& c : cfgs) for (int64_t ph : phases) {
    const ControlSimResult r = simulateControls(c.fps, c.vsync, true, ph);
    if (refB == 0) { refB = r.brk.size(); refP = r.plc.size(); }
    counts = counts && r.brk.size() == refB && r.plc.size() == refP && refB == 7 && refP == 8;
    taps = taps && r.tap.size() == 10;  // every tap fires once: none lost, none twice
    if (!r.brk.empty() && !r.plc.empty()) {
      worstLat = std::max({worstLat, r.brk[0] - 100 * kMs, r.plc[0] - 100 * kMs});
      latency = latency && r.brk[0] - 100 * kMs <= 2 * kMs && r.plc[0] - 100 * kMs <= 2 * kMs;
    } else latency = false;
    for (size_t i = 1; i < r.brk.size(); ++i) { const int64_t d = r.brk[i] - r.brk[i - 1] - 250 * kMs; worstWin250 = std::max(worstWin250, d); windows = windows && d >= 0 && d <= 2 * kMs; }
    for (size_t i = 1; i < r.plc.size(); ++i) { const int64_t d = r.plc[i] - r.plc[i - 1] - 200 * kMs; worstWin200 = std::max(worstWin200, d); windows = windows && d >= 0 && d <= 2 * kMs; }
    // frames still get drawn: the render side is not starved by the control loop
    const double ideal = double(c.fps) * 3.3;
    if (r.presents < int(0.5 * ideal) || r.presents > int(ideal) + 2) starved = true;
  }
  char buf[320];
  std::snprintf(buf, sizeof buf, "CONTROL TIMING (L6): Break x%zu / Place x%zu / taps x10 identical at 30, 60, 144, 500 fps with V-sync on and off (3 vblank phases each)", refB, refP);
  check(counts && taps, buf);
  std::snprintf(buf, sizeof buf, "CONTROL TIMING (L6): a press acts within 2 ms at every frame rate and V-sync mode (worst %.2f ms)", double(worstLat) / 1e6);
  check(latency, buf);
  std::snprintf(buf, sizeof buf, "CONTROL TIMING (L6): repeats land inside the 250 / 200 ms windows, at most 2 ms late (worst +%.2f / +%.2f ms)", double(worstWin250) / 1e6, double(worstWin200) / 1e6);
  check(windows, buf);
  check(!starved, "CONTROL TIMING (L6): the render side still gets a frame whenever it can take one (presents within 50-100% of the fps ideal)");
  for (const Cfg& c : {Cfg{30, true}, Cfg{60, true}}) {  // for contrast: the old loop, one pass per present
    const ControlSimResult o = simulateControls(c.fps, c.vsync, false, 0);
    if (!o.brk.empty() && !o.plc.empty() && o.brk.size() > 1)
      std::printf("  [info] old frame-locked loop at %d fps V-sync on: press latency %.1f ms, first Break repeat +%.1f ms late\n", c.fps,
                  double(o.brk[0] - 100 * kMs) / 1e6, double(o.brk[1] - o.brk[0] - 250 * kMs) / 1e6);
  }
}

}  // namespace lithokraft
