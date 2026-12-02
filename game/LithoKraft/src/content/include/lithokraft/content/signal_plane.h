// Signal plane access and the v3 -> v4 strength conversion for the 8-bit Trace upgrade (LK_SIGNAL_U8;
// JD 2026-12-02: signal 0..255, old saves x4 capped at 255, all math saturates, decay 1 per block).
// The plane itself is engine storage (SubChunk::signal, ChunkMap::getSignal / setSignal). This header is the
// game-side doorway: with LK_SIGNAL_U8 off every accessor reads and writes CellState bits 0-6 exactly as
// before (value-identical); with it on they read and write the plane.
// NOTE (stage 1): the sim does not call lkWireStrength / lkSetWireStrength yet. Routing the wire flood,
// the net fast paths, the mesher and the readouts through them is the next step and is tracked in the
// 8-bit Trace status file.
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

}  // namespace lithokraft