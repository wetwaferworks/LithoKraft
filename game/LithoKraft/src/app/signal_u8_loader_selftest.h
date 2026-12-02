// 8-bit Trace upgrade (LK_SIGNAL_U8): save-side tests -- SGNL v3 -> v4 byte migration, the SGPT plane payload
// codec, and the SGNL state version. Header-only; app/selftest.cpp includes it and calls
// runSignalU8LoaderSelfTest() once, next to the older SGNL migration checks. (2026-12-02)
#pragma once
#include <cstdio>
#include <memory>
#include <optional>
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"
#include "lithokraft/game/world_save.h"

namespace lithokraft {

inline int runSignalU8LoaderSelfTest() {
  using namespace litholattice;
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  check(cSignalSim::kStateVersion == (kSignalU8 ? 4 : 3),
        "SGNL v4: state version is 4 with LK_SIGNAL_U8 on and stays 3 when it is off");

  {  // v3 entries -> v4: out / out2 x4 saturating, scale = 1 after historyHi, every other byte copied.
    storage::ByteWriter v3;
    const uint8_t outs[4][2] = {{0, 0}, {63, 64}, {1, 200}, {65, 255}};
    for (int e = 0; e < 4; ++e) {
      v3.u64(0x1000ULL + uint64_t(e));
      v3.u8(outs[e][0]); v3.u8(outs[e][1]);
      v3.u8(1);                                      // pulse
      for (int i = 0; i < 7; ++i) v3.u8(uint8_t(0x40 + i));  // prevIn, prevSide, prevClk, history, timer, channel, beacon
      v3.u16(0xBEEF);                                // historyHi
      v3.u16(e == 3 ? 2 : 0);
      if (e == 3) { v3.u8(7); v3.u8(8); v3.u8(9); v3.u8(10); }
    }
    const auto v4 = cWorldSave::migrateSignalV3ToV4(v3.out);
    bool ok = v4.has_value();
    if (ok) {
      storage::ByteReader r(v4->data(), v4->size());
      for (int e = 0; e < 4 && ok; ++e) {
        ok = r.u64() == 0x1000ULL + uint64_t(e);
        ok = ok && r.u8() == lkStrengthV3ToV4(outs[e][0]) && r.u8() == lkStrengthV3ToV4(outs[e][1]);
        ok = ok && r.u8() == 1;
        for (int i = 0; i < 7 && ok; ++i) ok = r.u8() == uint8_t(0x40 + i);  // role fields are NOT touched by the byte step
        ok = ok && r.u16() == 0xBEEF && r.u8() == 1;                        // historyHi copied, scale = 1
        const uint16_t n = r.u16();
        ok = ok && n == (e == 3 ? 2 : 0);
        if (e == 3) ok = ok && r.u8() == 7 && r.u8() == 8 && r.u8() == 9 && r.u8() == 10;
      }
      ok = ok && r.ok() && r.done();
    }
    check(ok, "SGNL v4: v3 -> v4 migration scales out / out2 x4 saturating (0, 63->252, 64->255, 200->255, 255->255), sets scale = 1 after historyHi, copies everything else");
    storage::Bytes bad{1, 2, 3};
    check(!cWorldSave::migrateSignalV3ToV4(bad).has_value(), "SGNL v4: a truncated v3 blob fails migration cleanly");
    storage::Bytes cut = v3.out;
    cut.pop_back();
    check(!cWorldSave::migrateSignalV3ToV4(cut).has_value(), "SGNL v4: a v3 blob cut mid-entry fails migration cleanly (no trailing garbage accepted)");
    check(cWorldSave::migrateSignalV3ToV4(storage::Bytes{}).has_value() && cWorldSave::migrateSignalV3ToV4(storage::Bytes{})->empty(),
          "SGNL v4: an empty v3 blob migrates to an empty v4 blob");
  }

  {  // SGPT plane payload: round trip, omitEmpty, corrupt input.
    const storage::PayloadType t = cWorldSave::signalPlanePayload();
    auto makeCol = []() {
      auto c = std::make_unique<ChunkColumn>();
      c->cx = 3;
      c->cz = -2;
      c->subs[0] = std::make_unique<SubChunk>();
      c->subs[5] = std::make_unique<SubChunk>();
      return c;
    };
    auto a = makeCol();
    check(t.save(*a).empty() && t.omitEmpty, "SGPT: a column with no plane bytes saves nothing (omitEmpty), so files written with LK_SIGNAL_U8 off are unchanged");
    a->subs[0]->setSignal(0, 0, 0, 1);
    a->subs[0]->setSignal(15, 15, 15, 255);
    a->subs[5]->setSignal(4, 9, 7, 128);
    a->subs[5]->setSignal(4, 9, 8, 64);
    const storage::Bytes blob = t.save(*a);
    auto b = makeCol();
    bool ok = !blob.empty() && t.load(blob, *b);
    ok = ok && b->subs[0]->signalAt(0, 0, 0) == 1 && b->subs[0]->signalAt(15, 15, 15) == 255 && b->subs[5]->signalAt(4, 9, 7) == 128 &&
         b->subs[5]->signalAt(4, 9, 8) == 64 && b->subs[0]->signalAt(1, 0, 0) == 0 && b->subs[5]->signalAt(0, 0, 0) == 0;
    ok = ok && t.save(*b) == blob;  // stable re-encode
    check(ok, "SGPT: plane bytes (1, 255, 128, 64 across two sub-chunks) round-trip bit for bit and re-encode identically");
    auto c = makeCol();
    c->subs[5].reset();  // plane record for a sub-chunk the column does not have: corrupt
    check(!t.load(blob, *c), "SGPT: a plane record for a missing sub-chunk is refused");
    storage::Bytes trail = blob;
    trail.push_back(0);
    auto d = makeCol();
    check(!t.load(trail, *d), "SGPT: trailing garbage after the plane records is refused");
    storage::Bytes trunc(blob.begin(), blob.end() - 1);
    auto e = makeCol();
    check(!t.load(trunc, *e), "SGPT: a truncated plane record is refused");
    auto f = makeCol();
    check(t.load(storage::Bytes{}, *f), "SGPT: an empty payload loads as an empty plane");
    check(storage::kBlocksTag < kSignalPlaneTag, "SGPT: tag sorts after BLKS (payloads load in fourcc order and the plane needs the sub-chunks)");
    check(t.refuse.empty() == kSignalU8,
          kSignalU8 ? "SGPT (flag on): the plane payload is readable"
                    : "SGPT (flag off): a column carrying plane bytes is refused as a whole (stays unloaded, never half-applied, never generated over)");
  }
  return fails;
}

}  // namespace lithokraft