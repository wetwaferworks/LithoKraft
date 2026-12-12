// L6 (JD 2026-12-12, 14:52): controls and placement run on real time, never on present.
// ControlClock timers + the pacing policy the main loop uses while the render side is busy (V-sync FIFO, a slow GPU, a
// frame cap): the loop keeps polling input and running the game at a fixed real-time control rate and only submits a frame
// when the render side has taken the previous one (and the FPS cap, if any, allows it). control_timing_selftest.h runs this same
// code against simulated 30 / 60 / 144 / 500 fps with V-sync on and off. Header-only, no sim state.
#pragma once
#include <chrono>
#include <cstdint>

namespace lithokraft {

using ControlClock = std::chrono::steady_clock;

/// Hold-to-repeat gate shared by Break (250 ms) and Place (200 ms): true once `periodMs` of real time has passed since `last`.
inline bool repeatDue(ControlClock::time_point now, ControlClock::time_point last, int periodMs) {
  return now - last >= std::chrono::milliseconds(periodMs);
}

struct ControlPacer {
  std::chrono::nanoseconds period{1000000};  ///< control step while the render side is busy: 1 ms (1 kHz); LL_CONTROL_US overrides
  std::chrono::nanoseconds capPeriod{0};     ///< render.fps_cap as a submit spacing (0 = uncapped)
  ControlClock::time_point lastSubmit{};
  void setPeriodUs(int us) { if (us >= 100 && us <= 20000) period = std::chrono::microseconds(us); }
  void setCapFps(int fps) { capPeriod = fps > 0 ? std::chrono::nanoseconds(1000000000LL / fps) : std::chrono::nanoseconds(0); }
  /// Submit a frame only when the render side has taken the last one and the cap spacing has passed.
  bool shouldSubmit(bool renderTookLast, ControlClock::time_point now) const {
    return renderTookLast && (capPeriod.count() <= 0 || now - lastSubmit >= capPeriod);
  }
  void noteSubmit(ControlClock::time_point now) { lastSubmit = now; }
  /// How long a control-only iteration that started at `iterStart` should still sleep (never below 50 us).
  std::chrono::nanoseconds sleepFor(ControlClock::time_point iterStart, ControlClock::time_point now) const {
    const auto used = now - iterStart;
    const auto left = used >= period ? std::chrono::nanoseconds(0) : std::chrono::duration_cast<std::chrono::nanoseconds>(period - used);
    return left < std::chrono::microseconds(50) ? std::chrono::nanoseconds(std::chrono::microseconds(50)) : left;
  }
};

}  // namespace lithokraft
