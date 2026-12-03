// Signal plane access and the v3 -> v4 strength conversion for the 8-bit Trace upgrade (LK_SIGNAL_U8;
// JD 2026-12-02: signal 0..255, old saves x4 capped at 255, all math saturates, decay 1 per block).
// The plane itself is engine storage (SubChunk::signal, ChunkMap::getSignal / setSignal). This header is the
// game-side doorway: with LK_SIGNAL_U8 off every accessor reads and writes CellState bits 0-6 exactly as
// before (value-identical); with it on they read and write the plane.
// Stage 2 routes the wire sim through these accessors; stage 3 adds the component level helpers below
// (display levels published to the plane; counts and set-points kept in CellState within 7 bits).
#pragma once
#include <cstdint>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/component.h"
#include "lithokraft/content/signal_range.h"
#include "lithokraft/content/signal_sat_u8.h"
#include "lithokraft/content/trace_conn.h"
#include "litholattice/world/chunk_map.h"

namespace lithokraft {

/// Old 0..64 strength -> 0..255 for SGNL v4: x4, saturating at 255 (0 -> 0, 1 -> 4, 63 -> 252, 64 -> 255, any
/// out-of-range byte -> 255). Two saturating doublings through the shared helpers, so it can never wrap.
inline uint8_t lkStrengthV3ToV4(uint8_t old) {
  const uint8_t twice = lkSatAddU8(old, old);
  return lkSatAddU8(twice, twice);
}

/// Live wire / lamp / torch strength of one cell: CellState bits 0-6 (off) or the uint8 plane (on).
inline int lkWireStrength(const ChunkMap& w, int x, int y, int z) {
  if constexpr (kSignalU8) return int(w.getSignal(x, y, z));
  else return int(stValue(w.getState(x, y, z)));
}

/// Writes a strength, keeping the connection bits of the cell state like cTraceConn::withValue. On: clamps to
/// 0..255 with lkClampU8I32 (never wraps) and leaves the cell state untouched.
inline void lkSetWireStrength(ChunkMap& w, int x, int y, int z, int s) {
  if constexpr (kSignalU8) w.setSignal(x, y, z, lkClampU8I32(int32_t(s)));
  else w.setState(x, y, z, cTraceConn::withValue(w.getState(x, y, z), s));
}

/// SGNL v3 -> v4, role-aware part. A v3 entry whose memory still holds old-scale strengths is converted at
/// import, when the behaviour of the component is known. Only fields that really hold a strength are scaled;
/// delay lines (history, historyHi, Repeator prevIn / prevSide / prevClk / channel), timers, directions and
/// ids are left alone. `b` is the component's behaviour; unknown classes are left unchanged.
/// out / out2 are scaled by the byte migration (cWorldSave::migrateSignalV3ToV4) for every component.
void lkMigrateMemoryV3ToV4(const cCompBehavior* b, ComponentMemory& m);

/// TimerBuffer reload, in ticks: a full byte on (1..255, never scaled by 4), kMaxSignal off, exactly as before. The
/// count lives in component memory then (see cTimerBuffer). Its OUTPUT is a level: lkTimerOutLevel(count) = count x4
/// saturating, the same x4 SGNL v4 applies to a v3 save's saved output byte, so a loaded timer's first tick emits
/// exactly what the file held (no transient). Off: the count itself.
inline int lkTimerOutLevel(int count) {
  if constexpr (kSignalU8) return int(lkStrengthV3ToV4(lkClampU8I32(int32_t(count))));
  else return count;
}
inline constexpr int kReloadMax = kSignalU8 ? 255 : kMaxSignal;

/// Dialor, Latchor, Catchor and Fusor set-points stay 0..64 positions in CellState in both builds. On, position p drives
/// the level lkSetPointLevel(p) = p x 4 saturating (64 -> 255), the scale SGNL v4 gives old saves.
inline constexpr int kSetPointMax = kSignalU8 ? 64 : kMaxSignal;

/// Component pin inputs (MCSL-8 #5, 2026-12-03). On: clamp to 0..255 so an out-of-range or negative input can
/// never wrap or narrow. Off: the old expression unchanged (lkPinIn = identity, lkPinMin = std::min(v, kMaxSignal)).
inline int lkPinIn(int v) {
  if constexpr (kSignalU8) return int(lkClampU8I32(int32_t(v)));
  else return v;
}
inline int lkPinMin(int v) {
  if constexpr (kSignalU8) return int(lkClampU8I32(int32_t(v)));
  else return v < kMaxSignal ? v : kMaxSignal;
}
inline int lkSetPointLevel(int p) {
  if constexpr (kSignalU8) return int(lkStrengthV3ToV4(lkClampU8I32(int32_t(p))));
  else return p;
}

/// On: the step also publishes `level` (0..255) to the component's plane byte, which the readouts and the
/// mesher show. The cell state is left as built (it holds a setting). Off: the step unchanged.
inline ComponentStep lkPublishLevel(ComponentStep s, int level) {
  if constexpr (kSignalU8) s.level = int(lkClampU8I32(int32_t(level)));
  else (void)level;
  return s;
}

/// A step whose cell value IS its display level (out N readouts). On: bits 0-6 carry the level's palette
/// index (litholattice::signalPaletteIndex, 0..64, so nothing wraps at 127 and the look keeps today's
/// scale) and the full byte goes to the plane. Off: the step unchanged.
inline ComponentStep lkLevelStep(ComponentStep s, int level) {
  if constexpr (kSignalU8) {
    const int l = int(lkClampU8I32(int32_t(level)));
    s.state = litholattice::CellState((s.state & ~litholattice::CellState(0x7f)) | litholattice::CellState(litholattice::signalPaletteIndex(l)));
    s.level = l;
  } else {
    (void)level;
  }
  return s;
}

/// Colour lamp (8-bit Trace, on): the lamp keeps the real level 0..255 in its own CellState, so the 1-tick lamp delay
/// line, the remesh test and the saves carry it with no extra plane byte. Bits 0-6 hold the shade (signalPaletteIndex,
/// which the renderer reads, purple look unchanged); aux holds the offset of the level above that shade's lowest level
/// (0..4), so lkLampLevel(lkLampState(l)) == l for every l in 0..255. Off: the plain 0..64 value, as before.
inline int lkLampBase(int shade) { return shade <= 0 ? 0 : shade == 1 ? 1 : 4 * shade - 2; }
inline litholattice::CellState lkLampState(int v) {
  if constexpr (kSignalU8) {
    const int l = int(lkClampU8I32(int32_t(v)));
    const int s = litholattice::signalPaletteIndex(l);
    return litholattice::makeState(s, 0, l - lkLampBase(s), l > 0);
  } else {
    return litholattice::makeState(v, 0, 0, v > 0);
  }
}
inline int lkLampLevel(litholattice::CellState s) {
  if constexpr (kSignalU8) return std::min(255, lkLampBase(litholattice::stValue(s)) + litholattice::stAux(s));
  else return litholattice::stValue(s);
}

/// Tone block pitch step (8-bit Trace, on): the full 0..255 level maps onto the 64 semitone steps through the shared
/// palette mapping (0 silent, 1..5 the lowest note, 254..255 the highest). Off: the strength is the step.
inline int lkTonePitch(int level) {
  if constexpr (kSignalU8) return litholattice::signalPaletteIndex(level);
  else return level;
}

}  // namespace lithokraft
