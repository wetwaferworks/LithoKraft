// 8-bit Trace (LK_SIGNAL_U8): the SGNL v3 -> v4 byte migration, header-only so a small standalone test can run the
// real code. Written 2026-12-02 (stage 5); moved out of world_save.cpp unchanged, which now calls it.
#pragma once
#include <cstdint>
#include <optional>
#include "lithokraft/content/signal_plane.h"
#include "litholattice/storage/storage.h"

namespace lithokraft {

/// v3 entry: u64 key, 10x u8 (out, out2, pulse, prevIn, prevSide, prevClk, history, timer, channel, beacon),
/// u16 historyHi, u16 n, 2*n key bytes. v4 inserts u8 scale (=1) after historyHi. out / out2 are signal levels
/// for every component class (the TimerBuffer's saved output among them), so they scale x4 saturating here;
/// role fields scale later, at import (lkMigrateMemoryV3ToV4), when the scale byte reads 1.
inline std::optional<litholattice::storage::Bytes> lkMigrateSignalBytesV3ToV4(const litholattice::storage::Bytes& v3) {
  litholattice::storage::ByteReader r(v3.data(), v3.size());
  litholattice::storage::ByteWriter w;
  while (r.ok() && !r.done()) {
    w.u64(r.u64());
    w.u8(lkStrengthV3ToV4(r.u8()));  // out
    w.u8(lkStrengthV3ToV4(r.u8()));  // out2
    for (int i = 0; i < 8; ++i) w.u8(r.u8());
    w.u16(r.u16());  // historyHi
    w.u8(1);         // scale: role fields still in the old 0..64 scale
    const uint16_t n = r.u16();
    w.u16(n);
    for (uint16_t i = 0; i < n; ++i) { w.u8(r.u8()); w.u8(r.u8()); }
    if (!r.ok()) return std::nullopt;
  }
  if (!r.ok()) return std::nullopt;
  return w.out;
}

}  // namespace lithokraft

