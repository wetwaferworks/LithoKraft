// Signal range switch for the 8-bit Trace upgrade (JD 2026-12-02; rules sheet section f).
// LK_SIGNAL_U8 = 0 (default): the shipped 0..64 range. LK_SIGNAL_U8 = 1: the 0..255 range.
// ON is not playable until the uint8 signal plane (Douglas) and the SGNL v4 loader land: CellState
// bits 0-6 still carry wire strength and cap at 127. Goldens stay on the OFF path until the tests pass.
#pragma once

#ifndef LK_SIGNAL_U8
#define LK_SIGNAL_U8 0
#endif

namespace lithokraft {

inline constexpr bool kSignalU8 = LK_SIGNAL_U8 != 0;
/// Strongest signal (wire strength, component output): 64, or 255 under LK_SIGNAL_U8.
inline constexpr int kMaxSignal = kSignalU8 ? 255 : 64;
/// Strength lost per Trace block: 1 in both states (JD 1:03 PM ET 2026-12-02: decay 1, reach = kMaxSignal blocks).
inline constexpr int kSignalDecayPerBlock = 1;

static_assert(kMaxSignal == 64 || kMaxSignal == 255, "LK_SIGNAL_U8 selects 64 or 255 only");
static_assert(kSignalDecayPerBlock == 1, "JD 2026-12-02: decay is 1 per block");

}  // namespace lithokraft