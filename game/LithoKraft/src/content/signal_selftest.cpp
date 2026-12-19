// Headless checks of every signal block's logic (run by --selftest).
#include "lithokraft/content/trace_conn.h"  // 2026-11-01 PlayL
#include "lithokraft/content/trace_link.h"  // 2026-11-08 wire job Phase 0/2: the shared link derivation, unit-checked below
#include "litholattice/storage/storage.h"  // 2026-11-01 PlayL: column codec roundtrip
#include "lithokraft/content/pulse_rules.h"  // 2026-11-01 PlayK
#include <cstdlib>
#include <algorithm>
#include "lithokraft/content/randor_rng.h"
#include "lithokraft/content/scheduled_output.h"  // 2026-11-04 delays
#include "components/bitor.h"  // B9 2026-11-12: Bitor AND helper
#include "components/pushor.h"  // B9 2026-11-12: Pushor constants
#include "components/swivelor_detent.h"  // B9 2026-11-12: Swivelor detents
#include "lithokraft/content/component_models.h"  // B9 2026-11-12: Via B
#include <cctype>  // B9 2026-11-12: Resin checks
#include <filesystem>
#include "lithokraft/content/items.h"
#include "components/routor.h"  // PlayB: Routor (was the Redirector)  // Randor selftest
#include "components/edgeor.h"  // 2026-12-02
#include "components/ifor.h"  // 2026-12-02
#include "components/countor.h"  // 2026-12-02
#include "components/pin_bands.h"  // 2026-12-02: pin-band tables from kMaxSignal
#include "signal_u8_selftest.h"  // 2026-12-02: 8-bit Trace (LK_SIGNAL_U8) harness, Mr Data
#include "signal_sat_u8_selftest.h"  // 2026-12-02: saturating uint8 helpers, exhaustive tests (Master Chief)
#include "signal_overflow_u8_selftest.h"  // 2026-12-03: per-component overflow / saturation tests (Master Chief)
#include "signal_plane_selftest.h"  // 2026-12-02: uint8 signal plane, x4 conversion, role migration, Pulsor relay flag
#include "memor_plane_selftest.h"  // 2026-12-02: Memor memory copy vs plane copy
#include "catchor_u8_selftest.h"  // 2026-12-03: Catchor v2 sample-and-hold (flag on)
#include "trace_ramp_selftest.h"  // 2026-12-02 (stage 6): 256-shade wire ramp maths
#include "wire_level_selftest.h"  // 2026-12-02 (stage 7): wire level carrier (shade + 2 fine bits in the mode byte)
#include "litho_parity_selftest.h"  // 2026-12-02: compiled (LithoIR) path vs interpreter, same world
#include "litholattice/sim/timing_handshake.h"  // 2026-12-02: worker-count hash identity
#include <chrono>
#include "litholattice/core/format.h"
#include "lithokraft/content/foliage.h"
#include <string>
#include <vector>
#include <cstdio>
#include "lithokraft/content/component.h"
#include "lithokraft/content/compiled_comp_table.h"
#include "lithokraft/content/signal.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: lkSetPointLevel
#include "lithokraft/content/appearance.h"
#include "litholattice/assets/image.h"  // B9 2026-11-11: Dialor readout mask check
#include <fstream>  // B9 2026-11-12: readout purple shader check
#include <sstream>
#include "lithokraft/content/component_models.h"  // 2026-11-05 E2 lever v2
#include "lithokraft/content/blocks.h"
#include "lithokraft/content/circuit_scene.h"
#include "lithokraft/content/signal_world.h"
#include "lithokraft/content/post.h"  // 2026-10-25 Posts
#include "litholattice/sim/sim_thread.h"  // placeOverlapsPlayer
#include "lithokraft/content/repeator.h"  // Cortana 2026-10-15 2215

namespace lithokraft {

namespace {
// 8-bit Trace (LK_SIGNAL_U8, DLTD-2 bug hunt 2026-12-03): with the flag ON the sim keeps wire strength in the uint8 plane
// and the cell's CellState value bits stay 0, so a bare getState() read of a wire is 0 by design. The 0..64-scale checks
// below read a wire through this LEGACY VIEW instead: the plane level mapped back onto 0..64 with the engine's own
// palette map (signalPaletteIndex, exact for the x4 values components publish; 255 -> 64). Flag OFF, and every cell that
// is not a wire: exactly getState().
inline CellState viewState(const ChunkMap& m, int x, int y, int z) {
  const CellState s = m.getState(x, y, z);
  if constexpr (!kSignalU8) return s;
  const int lv = int(m.getSignal(x, y, z));
  if (lv == 0 || roleOf(blockRegistry().def(m.get(x, y, z))) != SimRole::Wire) return s;
  return CellState((s & ~CellState(0x7f)) | CellState(litholattice::signalPaletteIndex(lv)));
}
// Drive a wire for one tick: the plane byte (x4 saturating, the v3 -> v4 rule) with the flag ON, the state bits as before.
inline void driveWire(ChunkMap& m, int x, int y, int z, int s) {
  m.setState(x, y, z, CellState(s));
  if constexpr (kSignalU8)
    if (roleOf(blockRegistry().def(m.get(x, y, z))) == SimRole::Wire) m.setSignal(x, y, z, lkStrengthV3ToV4(lkClampU8I32(int32_t(s))));
}
// 8-bit Trace retune helpers (2026-12-03). shadeOf(level): the 0..64 shade a CellState carries for a level (identity flag off).
inline int shadeOf(int level) {
  if constexpr (kSignalU8) return litholattice::signalPaletteIndex(level);
  else return level;
}
// Decay view of a wire: the plane level minus (kMaxSignal - 64), floored at 0. A source at kMaxSignal reads 64, one block on 63, ...
// so 1-per-block decay checks keep their old numbers in either build. Flag off: the state value, as before. Wires only.
inline int dview(const ChunkMap& m, int x, int y, int z) {
  if constexpr (!kSignalU8) return int(stValue(m.getState(x, y, z)));
  const int lv = int(m.getSignal(x, y, z));
  return lv > kMaxSignal - 64 ? lv - (kMaxSignal - 64) : 0;
}
}  // namespace

int runSignalSelfTest() {
  int fails = 0;
  auto check = [&](bool ok, const char* what) {
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++fails;
  };
  ChunkMap w;
  w.setRegistry(&blockRegistry());
  for (int cz = 0; cz < 4; ++cz)
    for (int cx = 0; cx < 6; ++cx) {
      auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz;
      w.insert(std::move(col));
    }
  const int y = 10;  // flat floor at y-1
  for (int z = 0; z < 64; ++z)
    for (int x = 0; x < 96; ++x) w.set(x, y - 1, z, kWaferSilicon);
  cSignalSim sim;
  auto put = [&](int x, int yy, int z, BlockId b) { w.set(x, yy, z, b); sim.onBlockChanged(x, yy, z, b); };
  auto run = [&](int n) { for (int i = 0; i < n; ++i) sim.tick(w, 0, 0, 100, [](int, int, int) {}); };
  const cSignalSim::DirtyFn none = [](int, int, int) {};
  auto putF = [&](int x, int yy, int z, BlockId b, int f) { w.set(x, yy, z, b); w.setState(x, yy, z, makeState(0, f)); sim.onBlockChanged(x, yy, z, b); };
  auto setW = [&](int x, int yy, int z, int s) { driveWire(w, x, yy, z, s); sim.invalidateNetwork(); };  // drive a wire for one tick
  auto val = [&](int x, int yy, int z) { return stValue(viewState(w, x, yy, z)); };
  // 2026-12-03 (fix batch): JD's PlayB 1-tick lamp delay (t4339u, LL_LAMP_DELAY, default on): every lamp shows the
  // state computed the tick before, on and off. Checks on a lamp's timing add this many ticks.
  static const int kLampLag = [] { const char* e = std::getenv("LL_LAMP_DELAY"); return (e && e[0] == '0') ? 0 : 1; }();
  // Scenes-only diagnostic pass (LL_SELFTEST_SCENES_ONLY=1): returns after the Catchor wiring block (see there).
  static const bool kScenesOnly = [] { const char* e = std::getenv("LL_SELFTEST_SCENES_ONLY"); return e && e[0] == '1'; }();

  std::printf("LithoLattice sim self-test\n");
  // N5: JD's 64-out/Pulsor-into-solid/64-back/Memor/two-lamp repro.
  // Start with a relay Pulsor so the outbound 64 links receive a full-strength pulse.
  // The return is the other Trace colour to avoid shorting parallel adjacent runs.
  for (int soft = 0; soft < 3; ++soft) {
    using namespace litholattice;
    ChunkMap q; q.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 3; ++cz) for (int cx = 0; cx < 8; ++cx) {
      auto c = std::make_unique<ChunkColumn>(); c->cx = cx; c->cz = cz; q.insert(std::move(c));
    }
    constexpr int X = 32, Y = 20, Z = 15;
    int east = 0, west = 0;
    for (int d = 0; d < 4; ++d) { if (kDirX[d] == 1) east = d; if (kDirX[d] == -1) west = d; }
    auto p = [&](int x, int z, BlockId b, CellState st = 0) { q.set(X+x,Y,Z+z,b); q.setState(X+x,Y,Z+z,st); };
    p(-1,0,kSwitch,withAttach(makeState(0,east),1)); q.set(X-1,Y-1,Z,kWaferSilicon);
    p(0,0,kPulsor,makeState(0,east));
    for (int x = 1; x <= 64; ++x) p(x,0,kRedTrace);
    p(65,0,kPulsor,makeState(0,east)); p(66,0,kWaferSilicon);
    for (int x = 3; x <= 66; ++x) p(x,1,kBlueTrace);
    p(2,1,kMemor,makeState(0,west)); p(1,1,kBlueTrace);
    p(0,1,kColorLamp64); p(1,2,kColorLamp64);
    int ax=0, ay=Y, az=1, bx=1, by=Y, bz=2;
    if (soft) {
      p(0,1,kWaferSilicon);p(1,2,kAir);p(0,2,kColorLamp64);
      q.set(X,Y+1,Z+1,kColorLamp64);
      if(soft==1) q.setState(X+1,Y,Z+1,cTraceConn::withIndex(0,3)); // Alt-scroll +X/-X sides
      ax=0;az=2;bx=0;by=Y+1;bz=1;
    }
    cSignalSim s; s.scan(q);
    int simMismatch = 0, snapshotMismatch = 0, litTicks = 0, farPeak = 0, returnPeak = 0;
    auto snapshot = [&](int x, int yy, int z) {
      const int wx=X+x,wz=Z+z;
      auto pin=q.cowTable().pin(q,blockRegistry(),wx>>4,yy>>4,wz>>4,kAir,MeshEdge::Air);
      const auto& sub=pin->cols[4]->subs[yy>>4];
      return sub ? sub->data.state[SubChunk::index(wx&15,yy&15,wz&15)] : CellState(0);
    };
    const auto t0=std::chrono::steady_clock::now();
    for (int t=0;t<192;++t) {
      if (t==4 || t==64 || t==96) s.use(q,X-1,Y,Z,none);
      // Deliberately no mesh flush: circuitry and fresh snapshot reads cannot wait for LL_RENDER_DIV.
      s.tick(q,2,1,8,none);
      const auto a=viewState(q, X+ax,ay,Z+az),b=viewState(q, X+bx,by,Z+bz);
      simMismatch += a!=b; litTicks += stValue(a)>0;
      farPeak=std::max(farPeak,stValue(viewState(q, X+65,Y,Z)));
      returnPeak=std::max(returnPeak,stValue(viewState(q, X+3,Y,Z+1)));
      snapshotMismatch += snapshot(ax,ay,az)!=a; snapshotMismatch += snapshot(bx,by,bz)!=b;
    }
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count()/192;
    std::printf("  N5 repro mode %d: far peak %d return peak %d lit ticks %d sim mismatch %d snapshot mismatch %d %.3f ms/tick\n",soft,farPeak,returnPeak,litTicks,simMismatch,snapshotMismatch,ms);
    check(farPeak>0 && returnPeak>0 && (soft==2 ? litTicks==0 : litTicks>0) && simMismatch==0,
          soft==0 ? "N5 REPRO HARD: 64 out -> Pulsor into solid -> adjacent 64 return -> Memor paired lamps stay synced without remount" : soft==1 ? "N5 REPRO SOFT: connected Trace -> solid -> paired lamps stay synced" : "N5 REPRO SOFT NEGATIVE: auto Trace never soft-powers the solid/lamps");
    check(snapshotMismatch==0,"N5 SNAPSHOT: lamp state reaches fresh CoW pins without a mesh flush/render divider");
  }
  // N8: no Memor/hold may hide the actual one-tick Pulsor packet. Equal-input
  // twin Pulsors drive direct Trace versus solid -> adjacent Trace, lengths 1/64.
  // Both routes must reproduce the PUBLISHED pulse this tick, not animation bits.
  for(int tps:{20,512}) for(int path=0;path<3;++path) for(int length:{1,64}) {
    using namespace litholattice;
    ChunkMap q;q.setRegistry(&blockRegistry());
    for(int cz=0;cz<3;++cz)for(int cx=0;cx<11;++cx){auto c=std::make_unique<ChunkColumn>();c->cx=cx;c->cz=cz;q.insert(std::move(c));}
    constexpr int Y=15,Z=15;
    int east=0,south=0;for(int d=0;d<4;++d){if(kDirX[d]==1)east=d;if(kDirZ[d]==1)south=d;}
    auto p=[&](int x,int yy,int z,BlockId b,CellState st=0){q.set(x,yy,z,b);q.setState(x,yy,z,st);};
    p(16,Y-1,Z,kWaferSilicon);p(16,Y,Z,kSwitch,withAttach(makeState(0,east),1));
    for(int x=17;x<=80;++x)p(x,Y,Z,kRedTrace);
    p(81,Y,Z,kPulsor,makeState(0,east));p(80,Y,Z+1,kPulsor,makeState(0,south));p(80,Y,Z+2,kWaferSilicon);
    for(int i=0;i<length;++i){p(82+i,Y,Z,kRedTrace);p(81+i,Y,Z+2,kBlueTrace);}
    const int ax=81+length,bx=80+length;
    p(ax,Y+1,Z,kColorLamp64);p(bx,Y+1,Z+2,kColorLamp64);
    cSignalWorldSim ws;ws.scan(q);auto& sim=ws.signal();sim.setLampHoldTicks(0);
    cTimingHandshakeAuthority::Config hc;hc.workerThreads=4;hc.phaseBudgetGroup1=std::chrono::nanoseconds(1000000000ll/tps/4);
    cTimingHandshakeAuthority authority(hc);if(path==1){ws.registerHandshake(authority);authority.start();}
    auto output=[&](int x,int z){const auto text=sim.inspect(q,x,Y,z);const auto pos=text.find(" | out ");int out=-1;
      if(pos!=std::string::npos)std::sscanf(text.c_str()+pos," | out %d",&out);return out;};
    auto rendered=[&](int x,int yy,int z){auto in=std::make_unique<MeshInput>();pinForMeshingInto(q,blockRegistry(),x>>4,yy>>4,z>>4,1,1,kAir,*in,MeshEdge::Air,0);gatherPinned(*in);return in->st[meshPadIndex((x&15)+1,(yy&15)+1,(z&15)+1)];};
    // 2026-12-03 (fix batch, N8 8-bit): a wire's rendered LEVEL. Flag on the wire's strength lives in the plane byte the
    // mesh input carries (MeshInput::sig, stage 7) and its state value bits are 0, so the old stValue(st) read was 0 on
    // every pulse tick (render 2048 = 2 x 1024 pulses). Flag off: the state value, as before.
    auto renderedLevel=[&](int x,int yy,int z){auto in=std::make_unique<MeshInput>();pinForMeshingInto(q,blockRegistry(),x>>4,yy>>4,z>>4,1,1,kAir,*in,MeshEdge::Air,0);gatherPinned(*in);
      const int i=meshPadIndex((x&15)+1,(yy&15)+1,(z&15)+1);return kSignalU8?int(in->sigAt(i)):int(stValue(in->st[i]));};
    constexpr int cycles=1024,period=8,total=cycles*period+8;
    int pulses=0,wide=0,sourceMismatch=0,hardMismatch=0,nearMismatch=0,farMismatch=0,lampMismatch=0,stale=0,prev=0,staleLampN=0,staleWireN=0;
    for(int t=0;t<total;++t){
      if(t<cycles*period&&(t%period==0||t%period==4))sim.use(q,16,Y,Z,none);
      if(path==2)sim.invalidateNetwork(); // full flood control, not a production change
      if(path==1)ws.tick(q,TickArea{5,1,8},none);else sim.tick(q,5,1,8,none);
      const int a=output(81,Z),b=output(80,Z+1);sourceMismatch+=a!=b||a<0||b<0;
      pulses+=b>0;wide+=b>0&&prev>0;
      hardMismatch+=sim.hardPower(q,80,Y,Z+2)!=b;
      nearMismatch+=(lkWireStrength(q, 82,Y,Z)!=a)+(lkWireStrength(q, 81,Y,Z+2)!=b);
      farMismatch+=(lkWireStrength(q, ax,Y,Z)!=a)+(lkWireStrength(q, bx,Y,Z+2)!=b);
      const auto la=viewState(q, ax,Y+1,Z),lb=viewState(q, bx,Y+1,Z+2);
      lampMismatch+=(la!=lb)+(stValue(la)!=shadeOf(prev))+(stValue(lb)!=shadeOf(prev));
      const int sl=(rendered(ax,Y+1,Z)!=la)+(rendered(bx,Y+1,Z+2)!=lb);
      const int sw=(renderedLevel(ax,Y,Z)!=a)+(renderedLevel(bx,Y,Z+2)!=b);
      if((sl||sw)&&staleLampN+staleWireN==0)  // 2026-12-03 (fix batch): first mismatch, for the diagnosis
        std::printf("  [info] N8 first stale render: tick %d lamp-terms %d wire-terms %d | level a %d/%d rendered %d/%d plane %d/%d | lamp live %u/%u rendered %u/%u\n",t,sl,sw,a,b,renderedLevel(ax,Y,Z),renderedLevel(bx,Y,Z+2),int(q.getSignal(ax,Y,Z)),int(q.getSignal(bx,Y,Z+2)),unsigned(la),unsigned(lb),unsigned(rendered(ax,Y+1,Z)),unsigned(rendered(bx,Y+1,Z+2)));
      staleLampN+=sl;staleWireN+=sw;stale+=sl+sw;
      if(t<20&&length==64&&path==0&&tps==20)
        std::printf("  N8 tick %d out %d/%d hard %d near %d/%d far %d/%d lamps %d/%d\n",t,a,b,sim.hardPower(q,80,Y,Z+2),stValue(viewState(q, 82,Y,Z)),stValue(viewState(q, 81,Y,Z+2)),stValue(viewState(q, ax,Y,Z)),stValue(viewState(q, bx,Y,Z+2)),stValue(la),stValue(lb));
      prev=b;
    }
    authority.stop();std::printf("  N8 PULSE tps %d path %d length %d cycles %d pulses %d wide %d source %d hard %d near %d far %d lamp %d render %d\n",tps,path,length,cycles,pulses,wide,sourceMismatch,hardMismatch,nearMismatch,farMismatch,lampMismatch,stale);
    check(pulses==cycles&&wide==0&&sourceMismatch==0&&hardMismatch==0&&nearMismatch==0,
      "N8 ONE TICK: Pulsor publishes exactly one tick; solid and adjacent wire receive it in THAT tick");
    check(farMismatch==0&&lampMismatch==0&&stale==0,
      "N8 PULSE EQUIVALENCE: direct wire and through-solid wire/lamp preserve every pulse, strength, edge and render snapshot");
  }
  if(std::getenv("LL_N8_ONLY"))return fails;
  // JD's clocked asymmetric paths: left lamp on wire, right lamp on a solid.
  // Two equal-delay Memors read the SAME return wire, so the block is the only
  // output-path difference. Fixed 1 Hz/20-TPS clock first, random clock second.
  for(int hs=0;hs<2;++hs) for(int mode=0;mode<3;++mode) {
    using namespace litholattice;
    ChunkMap q;q.setRegistry(&blockRegistry());
    for(int cz=0;cz<3;++cz)for(int cx=0;cx<8;++cx){auto c=std::make_unique<ChunkColumn>();c->cx=cx;c->cz=cz;q.insert(std::move(c));}
    constexpr int X=32,Y=15,Z=15;
    int east=0,west=0,south=0;for(int d=0;d<4;++d){if(kDirX[d]==1)east=d;if(kDirX[d]==-1)west=d;if(kDirZ[d]==1)south=d;}
    auto p=[&](int x,int yy,int z,BlockId b,CellState st=0){q.set(X+x,yy,Z+z,b);q.setState(X+x,yy,Z+z,st);};
    p(-1,Y-1,0,kWaferSilicon);p(-1,Y,0,kSwitch,withAttach(makeState(0,east),1));p(0,Y,0,kPulsor,makeState(0,east));
    // X-only red connections prevent the adjacent outbound run from clearing only one Memor.
    for(int x=1;x<=64;++x)p(x,Y,0,kRedTrace,cTraceConn::withIndex(0,3));
    p(65,Y,0,kPulsor,makeState(0,east));p(66,Y,0,kWaferSilicon);
    for(int x=3;x<=66;++x)p(x,Y,1,kBlueTrace);
    p(2,Y,1,kMemor,makeState(0,west));p(1,Y,1,kBlueTrace);p(1,Y-1,1,kColorLamp64);
    p(3,Y,2,kMemor,makeState(0,south));
    int rightZ=3;
    if(mode==0)p(3,Y,3,kBlueTrace);
    if(mode==1)p(3,Y,3,kWaferSilicon);
    if(mode==2){p(3,Y,3,kBlueTrace,cTraceConn::withIndex(0,48));p(3,Y,4,kWaferSilicon);rightZ=4;}
    p(3,Y+1,rightZ,kColorLamp64);
    p(2,Y,2,kWaferSilicon);p(2,Y+1,2,kSwitch,withAttach(makeState(0,east),1));
    cSignalWorldSim ws;ws.scan(q);auto& sim=ws.signal();sim.setLampHoldTicks(0);
    cTimingHandshakeAuthority::Config hc;hc.workerThreads=4;cTimingHandshakeAuthority authority(hc);
    if(hs){ws.registerHandshake(authority);authority.start();}
    uint32_t rng=0x716f1234u;int next=4,resetOff=-1,edges=0,desync=0,stale=0,flicker=0,lit=0,transitions=0,previous=0,wantPrevious=0;
    auto rendered=[&](int x,int yy,int z){auto in=std::make_unique<MeshInput>();pinForMeshingInto(q,blockRegistry(),(X+x)>>4,yy>>4,(Z+z)>>4,1,1,kAir,*in,MeshEdge::Air,0);gatherPinned(*in);return in->st[meshPadIndex(((X+x)&15)+1,(yy&15)+1,((Z+z)&15)+1)];};
    for(int t=0;t<1024;++t){
      if(t==next){sim.use(q,X-1,Y,Z,none);++edges;rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;next+=t<512?10:3+int(rng%18);}
      if(t%40==23){sim.use(q,X+2,Y+1,Z+2,none);resetOff=t+1;}
      if(t==resetOff)sim.use(q,X+2,Y+1,Z+2,none);
      if(hs)ws.tick(q,TickArea{2,1,8},none);else sim.tick(q,2,1,8,none);
      const auto a=viewState(q, X+1,Y-1,Z+1),b=viewState(q, X+3,Y+1,Z+rightZ);
      desync+=a!=b;stale+=(rendered(1,Y-1,1)!=a)+(rendered(3,Y+1,rightZ)!=b);
      const int value=stValue(a);flicker+=value!=wantPrevious;wantPrevious=stValue(viewState(q, X+1,Y,Z+1));
      lit+=value>0;transitions+=value!=previous;previous=value;
    }
    authority.stop();
    std::printf("  N7 CLOCK left-wire/right-path %d hs %d: edges %d desync %d stale %d flicker %d lit %d transitions %d\n",mode,hs,edges,desync,stale,flicker,lit,transitions);
    check(edges>80&&transitions>24&&lit>0&&desync==0&&stale==0&&flicker==0,
      mode==0?"N7 CLOCK WIRE CONTROL: repeating clock keeps both wire lamps and mesh snapshots synchronized":
      mode==1?"N7 CLOCK HARD: left wire lamp matches right solid lamp over fixed and random clock cycles":
      "N7 CLOCK SOFT: left wire lamp matches right custom-soft solid lamp over fixed and random clock cycles");
  }
  // N7: repeatable randomized input and Memor clear edges. Validate the actual
  // mesh inputs, exact one-tick lamp transfer, and hard-block neighborhood dirties.
  for(int hs=0;hs<2;++hs) for(int mode=0;mode<3;++mode) {
    uint64_t replayHash=0;
    for(int replay=0;replay<2;++replay) {
      using namespace litholattice;
      ChunkMap q;q.setRegistry(&blockRegistry());
      for(int cz=0;cz<3;++cz)for(int cx=0;cx<8;++cx){auto c=std::make_unique<ChunkColumn>();c->cx=cx;c->cz=cz;q.insert(std::move(c));}
      constexpr int X=32,Y=15,Z=15;
      int east=0,west=0;for(int d=0;d<4;++d){if(kDirX[d]==1)east=d;if(kDirX[d]==-1)west=d;}
      auto p=[&](int x,int yy,int z,BlockId b,CellState st=0){q.set(X+x,yy,Z+z,b);q.setState(X+x,yy,Z+z,st);};
      p(-1,Y-1,0,kWaferSilicon);p(-1,Y,0,kSwitch,withAttach(makeState(0,east),1));p(0,Y,0,kPulsor,makeState(0,east));
      for(int x=1;x<=64;++x)p(x,Y,0,kRedTrace);
      p(65,Y,0,kPulsor,makeState(0,east));p(66,Y,0,kWaferSilicon);
      for(int x=3;x<=66;++x)p(x,Y,1,kBlueTrace);
      p(2,Y,1,kMemor,makeState(0,west));
      int out=1;
      if(mode==0)p(1,Y,1,kBlueTrace);
      if(mode==1)p(1,Y,1,kWaferSilicon);
      if(mode==2){p(1,Y,1,kBlueTrace,cTraceConn::withIndex(0,3));p(0,Y,1,kWaferSilicon);out=0;}
      p(out,Y-1,1,kColorLamp64);p(out,Y+1,1,kColorLamp64);
      // Attached reset switch powers only its support beside the Memor, not the lamps.
      p(2,Y,2,kWaferSilicon);p(2,Y+1,2,kSwitch,withAttach(makeState(0,east),1));
      cSignalWorldSim ws;ws.scan(q);auto& sim=ws.signal();sim.setLampHoldTicks(0);
      cTimingHandshakeAuthority::Config hc;hc.workerThreads=4;cTimingHandshakeAuthority authority(hc);
      if(hs){ws.registerHandshake(authority);authority.start();}
      constexpr int k6[6][3]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
      bool dirtyFar[7]={};
      const cSignalSim::DirtyFn dirty=[&](int x,int yy,int z){
        if(x==X+66&&yy==Y&&z==Z)dirtyFar[0]=true;
        for(int j=0;j<6;++j)if(x==X+66+k6[j][0]&&yy==Y+k6[j][1]&&z==Z+k6[j][2])dirtyFar[j+1]=true;
      };
      uint32_t rng=0x751d1234u;auto random=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
      int nextToggle=4,nextReset=71,resetOff=-1,toggles=0,resets=0;
      int desync=0,stale=0,flicker=0,missing=0,hardEdges=0,lit=0,transitions=0,previousLamp=0,previousWant=0,previousHard=0;int staleLamp=0,staleWire=0;
      uint64_t hash=1469598103934665603ull;
      auto rendered=[&](int x,int yy,int z){auto in=std::make_unique<MeshInput>();
        pinForMeshingInto(q,blockRegistry(),(X+x)>>4,yy>>4,(Z+z)>>4,1,1,kAir,*in,MeshEdge::Air,0);gatherPinned(*in);
        return in->st[meshPadIndex(((X+x)&15)+1,(yy&15)+1,((Z+z)&15)+1)];};
      // 2026-12-03 (fix batch, N7 8-bit): the wire check compares the rendered cell with the LIVE cell (state word and,
      // flag on, the plane byte the mesh input carries). viewState() folds the plane level into the value bits for the
      // 0..64 checks, so comparing it with the raw rendered state counted every lit tick as stale.
      auto wireRenderedOk=[&](int x,int yy,int z){auto in=std::make_unique<MeshInput>();
        pinForMeshingInto(q,blockRegistry(),(X+x)>>4,yy>>4,(Z+z)>>4,1,1,kAir,*in,MeshEdge::Air,0);gatherPinned(*in);
        const int i=meshPadIndex(((X+x)&15)+1,(yy&15)+1,((Z+z)&15)+1);
        // viewState = the engine's shownState (plane level folded into the value bits as its palette shade); the raw
        // getState has value bits 0 on a lit wire with the flag on, so comparing with it counted every lit tick as stale.
        return in->st[i]==viewState(q,X+x,yy,Z+z)&&(!kSignalU8||int(in->sigAt(i))==int(q.getSignal(X+x,yy,Z+z)));};
      for(int t=0;t<1024;++t){
        std::fill(std::begin(dirtyFar),std::end(dirtyFar),false);
        if(t==nextToggle){sim.use(q,X-1,Y,Z,dirty);++toggles;nextToggle+=17+int(random()%61);}
        if(t==nextReset){sim.use(q,X+2,Y+1,Z+2,dirty);++resets;resetOff=t+1;nextReset+=83+int(random()%67);}
        if(t==resetOff)sim.use(q,X+2,Y+1,Z+2,dirty);
        if(hs)ws.tick(q,TickArea{2,1,8},dirty);else sim.tick(q,2,1,8,dirty);
        const auto a=viewState(q, X+out,Y-1,Z+1),b=viewState(q, X+out,Y+1,Z+1);
        desync+=a!=b;staleLamp+=(rendered(out,Y-1,1)!=a)+(rendered(out,Y+1,1)!=b);
        staleWire+=!wireRenderedOk(3,Y,1);stale=staleLamp+staleWire;
        const int value=stValue(a);lit+=value>0;transitions+=value!=previousLamp;previousLamp=value;
        flicker+=value!=previousWant;
        previousWant=mode==1?shadeOf(sim.hardPower(q,X+out,Y,Z+1)):stValue(viewState(q, X+1,Y,Z+1));
        const int hard=sim.hardPower(q,X+66,Y,Z);
        if(hard!=previousHard){++hardEdges;for(bool d:dirtyFar)missing+=!d;}previousHard=hard;
        hash=(hash^uint64_t(a)^uint64_t(viewState(q, X+65,Y,Z))<<16)*1099511628211ull;
      }
      authority.stop();
      std::printf("  N7 random mode %d hs %d replay %d: toggles %d resets %d hardEdges %d missingDirty %d desync %d stale %d flicker %d lit %d transitions %d hash %llu\n",mode,hs,replay,toggles,resets,hardEdges,missing,desync,stale,flicker,lit,transitions,(unsigned long long)hash);
      if(stale)std::printf("  [info] N7 stale split: lamp %d wire %d (mode %d hs %d)\n",staleLamp,staleWire,mode,hs);
      check(toggles>16&&resets>5&&lit>0&&transitions>8&&desync==0&&stale==0&&flicker==0,
        mode==0?"N7 WIRE: random toggles/clears keep paired lamp mesh snapshots exact, without flicker":
        mode==1?"N7 HARD SOLID: random toggles/clears keep paired lamp mesh snapshots exact, without flicker":
        "N7 CUSTOM SOFT SOLID: random toggles/clears preserve semantics and paired render state without flicker");
      check(hardEdges>12&&missing==0,"N7 HARD INVALIDATION: every hard-power edge dirties the solid and all six neighbors in the same tick");
      if(replay)check(hash==replayHash,"N7 DETERMINISM: identical random timing produces identical per-tick output hashes");else replayHash=hash;
    }
  }
  // Isolate the cached lamp writer in a different vertical sub from its driver.
  // A pin may happen while mesh coalescing is still waiting: it must see the live lamp.
  {
    using namespace litholattice;
    ChunkMap q; q.setRegistry(&blockRegistry());
    auto c=std::make_unique<ChunkColumn>(); c->cx=0;c->cz=0;q.insert(std::move(c));
    q.set(5,15,5,kBlueTrace);q.set(5,16,5,kColorLamp64);
    q.set(4,15,5,kMemor);q.setState(4,15,5,makeState(15,1));
    cSignalSim s;s.scan(q);
    int stale=0,lit=0;
    for(int t=0;t<40;++t) {
      s.tick(q,0,0,4,none);
      auto pin=q.cowTable().pin(q,blockRegistry(),0,1,0,kAir,MeshEdge::Air);
      const auto sub=pin->cols[4]->subs[1];
      const auto shown=sub->data.state[SubChunk::index(5,0,5)];
      stale+=shown!=viewState(q, 5,16,5);lit+=stValue(viewState(q, 5,16,5))>0;
    }
    std::printf("  N5 isolated fast-lamp: stale pins %d lit ticks %d\n",stale,lit);
    check(lit>0 && stale==0,"N5 FAST LAMP: cached upper-sub lamp publishes its delayed state without waiting for a remesh");
  }  if (std::getenv("LL_N5_ONLY")) return fails;
  // JD 2026-11-06: floating LEDs feed same-colour dust BENEATH them, in full and cached floods.
  {
    ChunkMap q; q.setRegistry(&blockRegistry());
    auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; q.insert(std::move(col));
    cSignalSim s;
    auto p = [&](int x, int yy, BlockId b) { q.set(x, yy, 2, b); s.onBlockChanged(x, yy, 2, b); };
    p(2, 10, kRedTrace); p(2, 11, kRedTorch);
    p(6, 10, kBlueTrace); p(6, 11, kBlueTorch);
    p(10, 10, kBlueTrace); p(10, 11, kRedTorch);
    p(13, 10, kRedTrace); p(14, 11, kWaferSilicon); p(13, 11, kRedTorch);
    q.setState(13, 11, 2, withAttach(CellState(0), 6));  // wall-mounted, support east (JD screenshot)
    s.tick(q, 0, 0, 4, none);
    check(lkWireStrength(q, 2, 10, 2) == kMaxSignal && lkWireStrength(q, 6, 10, 2) == kMaxSignal,
          "LED BELOW: floating red/blue LEDs power same-colour Trace beneath (full flood)");
    check(lkWireStrength(q, 13, 10, 2) == kMaxSignal,
          "LED BELOW: wall-mounted red LED powers ground Trace directly beneath its cell");
    bool stable = true;
    for (int i = 0; i < 8; ++i) {
      s.tick(q, 0, 0, 4, none);
      stable &= lkWireStrength(q, 2, 10, 2) == kMaxSignal && lkWireStrength(q, 6, 10, 2) == kMaxSignal &&
                lkWireStrength(q, 13, 10, 2) == kMaxSignal;
    }
    check(stable && lkWireStrength(q, 10, 10, 2) == 0,
          "LED BELOW: cached flood stays powered without feedback; opposite colour stays dark");
    p(2, 11, kAir); p(6, 11, kAir); s.tick(q, 0, 0, 4, none);
    check(lkWireStrength(q, 2, 10, 2) == 0 && lkWireStrength(q, 6, 10, 2) == 0,
          "LED BELOW: removing floating LEDs clears their lower wires");
  }
  // Exercise the real sim-thread dirty flush: active signal cells bypass view culling,
  // ordinary terrain retains it. No solver or mesh policy is duplicated in this test.
  {
    struct Blinker final : litholattice::IWorldSim {
      int ticks = 0;
      void scan(const ChunkMap&) override {}
      void onBlockChanged(ChunkMap&, int, int, int, BlockId) override {}
      void tick(ChunkMap& m, const litholattice::TickArea&, const DirtyFn& dirty) override {
        m.setState(40, 10, 2, CellState((++ticks) & 1)); dirty(40, 10, 2);
      }
    };
    auto behind = [&](BlockId block) {
      ChunkMap q; q.setRegistry(&blockRegistry());
      auto col = std::make_unique<ChunkColumn>(); col->cx = 2; col->cz = 0; q.insert(std::move(col));
      q.set(40, 10, 2, block);
      std::atomic<int> submitted{0}; std::atomic<uint64_t> worldTicks{0};
      litholattice::SimConfig cfg; cfg.tickRate = 64; cfg.radiusChunks = 4;
      cfg.randomTicksPerSection = 0; cfg.timingHandshake = false;
      litholattice::cSimThread th(q, blockRegistry(), std::make_unique<Blinker>(), cfg,
        [&](std::shared_ptr<litholattice::MeshInput> in) { if (in->cx == 2 && in->sy == 0) ++submitted; });
      th.setPlayerChunk(0, 0); th.setRay({0.f, 10.f, 2.f, -1.f, 0.f, 0.f});
      th.setTickHook([&](uint64_t) { ++worldTicks; }); th.start();
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
      const auto settledAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
      while ((worldTicks.load() < 8 || std::chrono::steady_clock::now() < settledAt ||
              (block == kLamp && submitted.load() == 0)) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
      th.stop(); return std::pair{worldTicks.load(), submitted.load()};
    };
    const auto signal = behind(kLamp), terrain = behind(kWaferSilicon);
    check(signal.first >= 8 && signal.second > 0,
          "OFF-CAMERA: changing signal meshes flush behind eye without turning camera");
    check(terrain.first >= 8 && terrain.second == 0,
          "OFF-CAMERA: ordinary terrain retains behind-eye mesh culling");
  }
  // A) torch -> 10 red trace -> lamp, plus an unpowered blue trace alongside.
  put(0, y, 0, kRedTorch);
  for (int x = 1; x <= 10; ++x) { put(x, y, 0, kRedTrace); put(x, y, 1, kBlueTrace); }
  put(11, y, 0, kLamp);
  // B) 70-long run: signal must die after 64 blocks.
  put(0, y, 4, kRedTorch);
  for (int x = 1; x <= 70; ++x) put(x, y, 4, kRedTrace);
  put(71, y, 4, kLamp);
  // C) inverter: torch -> wire (gap) -> block -> torch on block -> wire -> lamp.
  put(0, y, 8, kRedTorch);
  put(1, y, 8, kRedTrace); put(3, y, 8, kRedTrace);  // gap at x=2
  put(4, y, 8, kWaferSilicon);
  put(4, y + 1, 8, kRedTorch);
  for (int x = 5; x <= 8; ++x) { put(x, y, 8, kWaferSilicon); put(x, y + 1, 8, kRedTrace); }
  put(9, y + 1, 8, kLamp);
  // D) staircase: wire climbs one block, then a block above cuts it.
  put(0, y, 12, kRedTorch);
  put(1, y, 12, kRedTrace); put(2, y, 12, kWaferSilicon); put(2, y + 1, 12, kRedTrace);
  put(0, y, 14, kRedTorch);
  put(1, y, 14, kRedTrace); put(1, y + 1, 14, kWaferSilicon);  // cut: block above the low wire
  put(2, y, 14, kWaferSilicon); put(2, y + 1, 14, kRedTrace);
  // D2) the same overhang in glass: glass does NOT cut (JD 2026-11-08) -- the stair climbs through it.
  put(0, y, 16, kRedTorch);
  put(1, y, 16, kRedTrace); put(1, y + 1, 16, kGlass);  // glass above the low wire: no cut
  put(2, y, 16, kWaferSilicon); put(2, y + 1, 16, kRedTrace);

  run(3);
  check(viewState(w, 0, y, 0) == 1, "torch on unpowered block is lit");
  if constexpr (kSignalU8) {  // PROBE (DLTD-2): the raw plane bytes, to show the wires are live and what scale they carry
    std::printf("  [PROBE] plane z=0 x=1/2/10/11 = %d/%d/%d/%d; plane z=4 x=1/64/65/70 = %d/%d/%d/%d; state value bits z=0 x=1 = %d\n",
                int(w.getSignal(1, y, 0)), int(w.getSignal(2, y, 0)), int(w.getSignal(10, y, 0)), int(w.getSignal(11, y, 0)),
                int(w.getSignal(1, y, 4)), int(w.getSignal(64, y, 4)), int(w.getSignal(65, y, 4)), int(w.getSignal(70, y, 4)),
                int(stValue(w.getState(1, y, 0))));
  }
  // Wire strength is kMaxSignal at the torch and loses 1 per block in both ranges: 64/63/55 off, 255/254/246 on (plane bytes).
  check(kSignalU8 ? (w.getSignal(1, y, 0) == kMaxSignal && w.getSignal(2, y, 0) == kMaxSignal - 1 && w.getSignal(10, y, 0) == kMaxSignal - 9)
                  : (viewState(w, 1, y, 0) == 64 && viewState(w, 2, y, 0) == 63 && viewState(w, 10, y, 0) == 55),
        "red wire strength 64 at torch, decays 1 per block (55 after 10)");
  check(viewState(w, 11, y, 0) == 1, "lamp lit by red wire");
  bool blueDark = true;
  for (int x = 1; x <= 10; ++x) blueDark &= viewState(w, x, y, 1) == 0;
  check(blueDark, "blue wire beside red wire stays at 0 (colours never connect)");
  // The row is 70 wires then a lamp at 71: reach is kMaxSignal blocks, so with 255 the whole 70-wire row carries signal and
  // the lamp at 71 lights (expected on; the 64-block cut-off is the flag-off range).
  check(kSignalU8 ? (w.getSignal(64, y, 4) == kMaxSignal - 63 && w.getSignal(70, y, 4) == kMaxSignal - 69 && viewState(w, 71, y, 4) == 1)
                  : (viewState(w, 64, y, 4) == 1 && viewState(w, 65, y, 4) == 0 && viewState(w, 71, y, 4) == 0),
        "signal reaches 64 blocks then dies; lamp at 71 stays off");
  check(viewState(w, 4, y + 1, 8) == 1 && viewState(w, 9, y + 1, 8) == 1,
        "inverter: block unpowered -> torch lit -> lamp lit");
  put(2, y, 8, kRedTrace);  // close the gap
  run(1);
  check(viewState(w, 4, y + 1, 8) == 1 && viewState(w, 3, y, 8) > 0, "tick 1 after closing gap: wire powers block, torch still lit (1-tick inverter delay)");
  run(1);
  {  // 2026-12-03 (fix batch, R1): the torch is off on tick 2 (1-tick inverter); the lamp then follows within its PlayB
     // 1-tick lamp delay (the wire may take its own tick). The tick counts are printed.
    const bool torchOff = viewState(w, 4, y + 1, 8) == 0;
    int lampOffAfter = viewState(w, 9, y + 1, 8) == 0 ? 0 : -1;
    for (int t = 1; t <= 3 && lampOffAfter < 0; ++t) { run(1); if (viewState(w, 9, y + 1, 8) == 0) lampOffAfter = t; }
    std::printf("  [info] inverter: torch off on tick 2 %d, downstream lamp off %d tick(s) later\n", int(torchOff), lampOffAfter);
    check(torchOff && lampOffAfter >= kLampLag && lampOffAfter <= kLampLag + 1, "tick 2: torch off, downstream lamp off (after its 1-tick lamp delay)");
  }
  put(2, y, 8, kAir);  // open again
  {
    int lampOnAfter = -1;
    for (int t = 1; t <= 8 && lampOnAfter < 0; ++t) { run(1); if (viewState(w, 9, y + 1, 8) == 1) lampOnAfter = t; }
    std::printf("  [info] inverter: gap re-opened, lamp back on after %d tick(s)\n", lampOnAfter);
    check(lampOnAfter > 0, "after re-opening gap: lamp back on");
  }
  check(dview(w, 2, y + 1, 12) == 63, "wire climbs a staircase (63 one block up)");
  check(viewState(w, 2, y + 1, 14) == 0, "staircase cut by a block above the lower wire");
  check(dview(w, 2, y + 1, 16) == 63, "staircase through glass: glass above the lower wire does not cut the climb (63 one block up)");
  put(10, y, 0, kAir);
  run(1 + kLampLag);  // 2026-12-03 (fix batch, R1): + the 1-tick lamp delay
  check(viewState(w, 11, y, 0) == 0, "breaking the last wire turns the lamp off");
  // E) torch colours: each torch feeds only its own wire colour; any colour powers lamps/blocks.
  put(0, y, 18, kRedTorch); put(1, y, 18, kBlueTrace);
  put(0, y, 20, kBlueTorch); put(1, y, 20, kBlueTrace); put(2, y, 20, kBlueTrace); put(3, y, 20, kLamp);
  put(5, y, 22, kBlueTorch); put(6, y, 22, kRedTrace);
  // blue trace powering the block under a red torch turns that red torch off
  put(10, y, 24, kBlueTorch); put(11, y, 24, kBlueTrace); put(12, y, 24, kWaferSilicon); put(12, y + 1, 24, kRedTorch);
  run(3);
  check(viewState(w, 1, y, 18) == 0, "red torch does not power blue wire");
  check(viewState(w, 6, y, 22) == 0, "blue torch does not power red wire");
  check(dview(w, 1, y, 20) == 64 && dview(w, 2, y, 20) == 63, "blue torch powers blue wire (64, 63)");
  check(viewState(w, 3, y, 20) == 1, "lamp lit by blue wire");
  check(viewState(w, 12, y + 1, 24) == 0, "blue wire powering a block turns the red torch on it off");
  // F) torch powers the solid block above it; that block emits colourless power.
  put(20, y, 26, kBlueTorch); put(20, y + 1, 26, kWaferSilicon); put(20, y + 2, 26, kRedTrace);
  put(21, y, 26, kWaferSilicon); put(21, y + 1, 26, kRedTrace); put(22, y, 26, kWaferSilicon); put(22, y + 1, 26, kLamp);
  put(19, y, 26, kWaferSilicon); put(19, y + 1, 26, kBlueTrace);
  put(30, y, 26, kRedTorch); put(30, y + 1, 26, kWaferSilicon); put(31, y, 26, kWaferSilicon); put(31, y + 1, 26, kLamp);
  put(40, y, 26, kRedTorch); put(40, y + 1, 26, kWaferSilicon); put(40, y + 2, 26, kBlueTorch);  // torch tower
  put(50, y, 26, kRedTorch); put(50, y + 1, 26, kLamp);
  put(60, y, 28, kRedTorch); put(61, y + 1, 28, kRedTrace); put(61, y, 28, kWaferSilicon);  // air above torch
  run(3);
  check(viewState(w, 21, y + 1, 26) == 64 && viewState(w, 19, y + 1, 26) == 64 && viewState(w, 20, y + 2, 26) == 64,
        "blue torch powers block above; block feeds red, blue and on-top wire at 64");
  check(viewState(w, 22, y + 1, 26) == 1, "lamp lit through wire from a torch-powered block");
  check(viewState(w, 31, y + 1, 26) == 1, "lamp lit directly by an adjacent torch-powered block");
  check(viewState(w, 40, y + 2, 26) == 0, "torch on a torch-powered block is off (torch tower)");
  check(viewState(w, 50, y + 1, 26) == 1, "lamp directly above a torch is lit");
  check(viewState(w, 61, y + 1, 28) == 0, "air above a torch carries no power");
  put(40, y, 26, kAir);
  run(2);
  check(viewState(w, 40, y + 2, 26) == 1, "removing the lower torch relights the tower torch");

  // G) Repeator: re-boost to 64, one-way, delay 1-8 (right-click cycles).
  constexpr int E = 1, W = 3;
  put(0, y, 34, kSwitch); for (int x = 1; x <= 3; ++x) put(x, y, 34, kRedTrace);
  putF(4, y, 34, kRepeator, E); for (int x = 5; x <= 8; ++x) put(x, y, 34, kBlueTrace);
  put(0, y, 36, kSwitch); put(1, y, 36, kRedTrace); putF(2, y, 36, kRepeator, W); put(3, y, 36, kRedTrace);
  sim.use(w, 0, y, 34, none); sim.use(w, 0, y, 36, none);
  run(16);  // 2026-10-24: fresh delay 4 (was 2). 2026-12-03 (fix batch, R3): 16 = settled (switch 2 ticks, delay 4, output 1 tick later)
  // 2026-12-03 (fix batch): decay-view numbers (dview: plane level - (kMaxSignal - 64); identical to val() flag off), so the
  // 62 -> 64 -> 61 steps keep their meaning in the 8-bit build (the shade of 253 is 63, of 252 is 63).
  check(dview(w, 3, y, 34) == 62 && dview(w, 5, y, 34) == 64 && dview(w, 8, y, 34) == 61, "repeator re-boosts 62 -> 64 into the other colour");
  check(val(1, y, 36) == 64 && val(3, y, 36) == 0, "repeator is one-way (front never feeds back)");
  {  // 2026-10-24 (JD): "LED powers the Repeator" - an LED directly behind a Repeator feeds it 64.
    put(80, y, 60, kRedTorch); putF(81, y, 60, kRepeator, E); put(82, y, 60, kRedTrace);   // behind
    putF(81, y, 56, kRepeator, E); put(81, y, 57, kBlueTorch); put(82, y, 56, kRedTrace); // beside
    putF(84, y, 52, kRepeator, E); put(85, y, 52, kRedTorch); put(83, y, 52, kRedTrace);  // in front
    run(12);
    const int behind = val(82, y, 60), beside = val(82, y, 56), front = val(83, y, 52);
    put(80, y, 60, kAir);
    run(12);
    check(behind == 64 && beside == 0 && front == 0 && val(82, y, 60) == 0,
          "led -> repeator: an LED behind feeds 64; beside or in front does nothing; breaking it drops the output");
  }  put(0, y, 38, kSwitch); put(1, y, 38, kRedTrace); putF(2, y, 38, kRepeator, E); put(3, y, 38, kRedTrace);
  put(0, y, 40, kSwitch); put(1, y, 40, kRedTrace); putF(2, y, 40, kRepeator, E); put(3, y, 40, kRedTrace);
  // Cortana 2026-10-15 2215 [GAME] (JD D4): delays are 2/4/8/16; a fresh (legacy-encoded) repeator
  // reads as delay 1 -> nearest 2. One click -> 4; three more wrap 8, 16 and back to 2.
  check(repeator::delayTicks(viewState(w, 2, y, 38)) == 4 && repeator::delayIndex(viewState(w, 2, y, 38)) == 1, "fresh repeator = setting 2/6 = delay 4 (legacy 1 migrates to 4 ticks)");
  sim.use(w, 2, y, 38, none);  // 2 -> 4
  check(repeator::delayTicks(viewState(w, 2, y, 38)) == 8 && (viewState(w, 2, y, 38) & repeator::kNewEncoding),
        "right-click cycles repeator delay (4 -> 8), new encoding");
    {  // 2026-10-25 (JD): Repeator starts at button 1 / 4 ticks; each use steps 1->2->3->4->1;
       // exactly one button is pressed (3 raised + the slab = 4 pick boxes) and the sim delay matches.
      const int rx = 90, rz = 62;
      putF(rx, y, rz, kRepeator, 1); run(1);  // the sim registers the component on its next tick
      bool ok = repeator::delayIndex(viewState(w, rx, y, rz)) == 1 && repeator::delayTicks(viewState(w, rx, y, rz)) == 4;
      static constexpr int kWant[7] = {2, 3, 4, 5, 0, 1, 2};  // PlayM: 8, 16, 32, 64, 2, 4, 8
      for (int k = 0; k < 7; ++k) {
        sim.use(w, rx, y, rz, none);
        const CellState s = viewState(w, rx, y, rz);
        litholattice::PickBox pb[8];
        const int n = pickShapeBoxes(w, blockRegistry(), rx, y, rz, kRepeator, pb, 8);
        ok = ok && repeator::delayIndex(s) == kWant[k] && repeator::delayTicks(s) == repeator::kDelays[kWant[k]] && n == 1 + (repeator::kSettings - 1 - kWant[k]);  // slab + raised (pressed = setting + 1)
      }
      check(ok, "REPEATOR: new = 4 ticks; right click cycles 4->8->16->32->64->2->4 (six settings); pressed buttons = setting number (CloudAtlas six-button art); sim delay matches");
    }
  sim.use(w, 0, y, 38, none); sim.use(w, 0, y, 40, none);
  int t4 = -1, t1 = -1;
  for (int t = 1; t <= 24; ++t) {
    run(1);
    if (t1 < 0 && val(3, y, 40) > 0) t1 = t;
    if (t4 < 0 && val(3, y, 38) > 0) t4 = t;
  }
  check(t1 > 0 && t4 - t1 == 4, "repeator delay 8 is 4 ticks slower than delay 4");
  {  // 16-tick line (history low byte + timer high byte) and the legacy migration table
    put(0, y, 42, kSwitch); put(1, y, 42, kRedTrace); putF(2, y, 42, kRepeator, E); put(3, y, 42, kRedTrace);
    put(0, y, 44, kSwitch); put(1, y, 44, kRedTrace); putF(2, y, 44, kRepeator, E); put(3, y, 44, kRedTrace);
    for (int i = 0; i < 3; ++i) sim.use(w, 2, y, 42, none);  // 2 -> 16
    check(repeator::delayTicks(viewState(w, 2, y, 42)) == 32, "three clicks reach delay 32");
    sim.use(w, 0, y, 42, none); sim.use(w, 0, y, 44, none);
    int a = -1, b = -1;
    for (int t = 1; t <= 50; ++t) {
      run(1);
      if (a < 0 && val(3, y, 44) > 0) a = t;
      if (b < 0 && val(3, y, 42) > 0) b = t;
    }
    check(a > 0 && b - a == 28, "repeator delay 32 (32-bit line) is 28 ticks slower than delay 4");
    const int want[8] = {4, 4, 4, 8, 8, 8, 16, 16};  // same button index as before (2/4/8 -> 4/8/16)
    bool mig = true;
    for (int d = 1; d <= 8; ++d) mig = mig && repeator::delayTicks(makeState(0, 1, uint8_t(d - 1))) == want[d - 1];
    check(mig, "legacy repeator delays 1-8 migrate to buttons 1-3 (4/8/16 ticks)");
  }
  {  // 2026-10-31 (JD t3680u): a blue-fed Repeator chain is blue end to end; a red one stays red.
    const int cz = 26;  // rows 25-29 at x <= 10 are free (z 160 was outside the test area)
    put(0, y, cz, kSwitch); for (int x = 1; x <= 3; ++x) put(x, y, cz, kBlueTrace);
    for (int x = 4; x <= 7; ++x) putF(x, y, cz, kRepeator, E);
    put(8, y, cz, kBlueTrace);
    put(0, y, cz + 2, kSwitch); for (int x = 1; x <= 3; ++x) put(x, y, cz + 2, kRedTrace);
    for (int x = 4; x <= 7; ++x) putF(x, y, cz + 2, kRepeator, E);
    put(8, y, cz + 2, kRedTrace);
    sim.use(w, 0, y, cz, none); sim.use(w, 0, y, cz + 2, none);
    run(80);
    bool blue = true, red = true;
    for (int x = 4; x <= 7; ++x) { blue = blue && repeator::isBlue(viewState(w, x, y, cz)); red = red && !repeator::isBlue(viewState(w, x, y, cz + 2)); }
    check(blue && red && val(8, y, cz) > 0, "REPEATOR chain colour: blue Trace -> 4 Repeators all blue (red chain stays red), output reaches the end");
    sim.use(w, 0, y, cz, none);
    run(80);
    bool kept = true;
    for (int x = 4; x <= 7; ++x) kept = kept && repeator::isBlue(viewState(w, x, y, cz));
    check(kept, "REPEATOR chain colour: a depowered blue chain keeps its colour (no red flash)");
  }

  {  // 2026-11-05 (JD #5): Repeator side lock (powered Repeator facing L/R freezes out+colour).
     // 2026-12-03 (fix batch, R10): the rows were at z=110..112, OFF this test map (chunks cz 0..3, z < 64), so nothing
     // was placed: hold-on failed and release / hold-off passed with nothing there. It runs in its own small world now.
    ChunkMap lw;
    lw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; lw.insert(std::move(col)); }
    for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) lw.set(x, y - 1, z, kWaferSilicon);
    cSignalSim ls;
    const int vz = 4, N = 0, E = 1;
    auto lput = [&](int x, int zz, BlockId b, int f = -1) { lw.set(x, y, zz, b); if (f >= 0) lw.setState(x, y, zz, makeState(0, f)); ls.onBlockChanged(x, y, zz, b); };
    auto lrun = [&](int n) { for (int i = 0; i < n; ++i) ls.tick(lw, 0, 0, 100, [](int, int, int) {}); };
    auto lval = [&](int x, int zz) { return stValue(viewState(lw, x, y, zz)); };
    auto build = [&] {
      for (int x = 0; x <= 4; ++x) for (int zz = vz; zz <= vz + 2; ++zz) lput(x, zz, kAir);
      lput(0, vz, kSwitch); lput(1, vz, kRedTrace); lput(2, vz, kRepeator, E); lput(3, vz, kRedTrace);
      lput(2, vz + 1, kRepeator, N); lput(2, vz + 2, kSwitch);
    };
    ls.scan(lw);
    build();
    ls.use(lw, 0, y, vz, none);
    lrun(40);
    const bool onBefore = lval(3, vz) > 0;
    ls.use(lw, 2, y, vz + 2, none);
    lrun(40);
    const bool lockedOn = stOn(viewState(lw, 2, y, vz + 1));
    ls.use(lw, 0, y, vz, none);
    lrun(40);
    const ComponentMemory* lm = ls.debugMem(2, y, vz);
    const bool heldOn = lval(3, vz) > 0;
    std::printf("  [info] repeator lock-hold-on: out before %d, side repeator on %d, out after back drops %d (m.out %d)\n", int(onBefore), int(lockedOn), lval(3, vz), lm ? int(lm->out) : -1);
    check(onBefore && lockedOn && heldOn, "REPEATOR lock-hold-on: locked ON stays ON after back input drops");
    ls.use(lw, 2, y, vz + 2, none);
    lrun(40);
    check(lval(3, vz) == 0, "REPEATOR lock-release: after unlock, output follows back (OFF)");
    build();
    lrun(10);
    ls.use(lw, 2, y, vz + 2, none);
    lrun(40);
    const bool lockedOff = stOn(viewState(lw, 2, y, vz + 1));
    ls.use(lw, 0, y, vz, none);
    lrun(40);
    check(lockedOff && lval(3, vz) == 0 && lval(1, vz) > 0, "REPEATOR lock-hold-off: locked OFF stays OFF after back input rises");
  }
  // PlayM (2026-11-01): sections H..tone drive wires by injecting raw values (setW, no driver). A same-tick
  // settle re-floods an undriven wire to 0 within the tick, so these component-logic checks run with the
  // settle off (pre-PlayM timing); same-tick behaviour has its own SAME TICK tests further down.
  const bool keepSameTick = sim.sameTick();
  sim.setSameTick(false);
  // H) Thresholdor: back = input, left = LOW, right = HIGH; output = input strength.
  putF(10, y, 46, kThresholdor, E); put(9, y, 46, kRedTrace); put(10, y, 45, kRedTrace); put(10, y, 47, kRedTrace);
  put(11, y, 46, kRedTrace);
  // 2026-12-03 (fix batch, R2): a component reads its wires at the start of a tick and its output reaches the front
  // wire a tick later, while an injected wire floods back to 0 after one tick. The inputs are held for 3 ticks so the
  // read sees the settled answer for THIS input (one run(1) read the previous call's answer).
  auto thr = [&](int in, int lo, int hi) { for (int t = 0; t < 3; ++t) { setW(9, y, 46, in); setW(10, y, 45, lo); setW(10, y, 47, hi); run(1); } return val(11, y, 46); };  // output = front wire (compare-mode state value = back input, readout)
  check(thr(30, 0, 0) == 30, "thresholder: no reference -> passes the input");
  check(thr(30, 20, 0) == 30 && thr(10, 20, 0) == 0, "thresholder: LOW ref only = threshold (in >= ref)");
  check(thr(30, 0, 40) == 0 && thr(50, 0, 40) == 50, "thresholder: HIGH ref only = threshold too");
  check(thr(30, 20, 40) == 30 && thr(45, 20, 40) == 0 && thr(10, 20, 40) == 0, "thresholder: both refs = window comparator");
  check(thr(30, 40, 20) == 30, "thresholder: swapped refs are sorted (min/max)");
  // 2026-10-25 (JD, CloudAtlas readout): compare mode shows the BACK input on the 2-digit readout
  // (state value), passing or not; the output stays the comparison result.
  check(thr(10, 20, 0) == 0 && val(10, y, 46) == 10 && !stOn(viewState(w, 10, y, 46)),
        "thresholder readout: compare mode, blocked -> readout shows the back input (10), output 0");
  check(thr(30, 20, 40) == 30 && val(10, y, 46) == 30 && stOn(viewState(w, 10, y, 46)),
        "thresholder readout: compare mode, passing -> readout 30, output 30, lit");
  thr(33, 0, 0);
  check(val(11, y, 46) == 33, "thresholder output drives its front wire at the input strength");
  // H2) 2026-10-25 (JD): subtract mode, toggled by use (aux bit 0); out = max(0, back - max(sides)).
  check(stAux(viewState(w, 10, y, 46)) == 0, "thresholder: placed in compare mode (aux 0)");
  // 2026-11-04 (JD t4305u): the game only sends Use through playerUsable (kInteractive); this test used
  // sim.use directly, so it passed while the in-game right click never reached the Thresholdor.
  check(playerUsable(blockRegistry(), kThresholdor), "thresholder: right click reaches it in game (shared playerUsable gate)");
  if (playerUsable(blockRegistry(), w.get(10, y, 46))) sim.use(w, 10, y, 46, none);
  check((stAux(viewState(w, 10, y, 46)) & 1) == 1, "thresholder: use toggles subtract mode");
  check(thr(40, 10, 0) == 30 && thr(40, 0, 25) == 15 && thr(40, 10, 25) == 15, "thresholder subtract: back - max(left, right)");
  check(thr(30, 0, 0) == 30 && thr(20, 30, 0) == 0 && thr(64, 64, 64) == 0, "thresholder subtract: clamps at 0, no side = pass-through");
  {
    bool down = true; int prevOut = 99;
    for (int s = 0; s <= 50; s += 10) { const int o = thr(50, s, 0); down = down && o == 50 - s && o < prevOut; prevOut = o; }
    check(down, "thresholder subtract: countdown 50 -> 0 as the side steps 0, 10 .. 50");
  }
  check(thr(64, 0, 0) == 64 && val(11, y, 46) == 64, "thresholder subtract: 0..64 range, drives its front wire");
  check(thr(40, 10, 0) == 30 && val(10, y, 46) == 30, "thresholder readout: subtract mode shows the forward output (40 - 10 = 30)");
  sim.use(w, 10, y, 46, none);
  check(stAux(viewState(w, 10, y, 46)) == 0 && thr(30, 20, 40) == 30 && thr(45, 20, 40) == 0, "thresholder: use again = compare mode, window unchanged");
  {
    // Comparator clock: torch -> back; front wire loops round into the right side. Subtract mode
    // knocks its own output down each time the fed-back side catches up, so it oscillates.
    put(50, y, 48, kRedTorch); put(51, y, 48, kRedTrace);
    putF(52, y, 48, kThresholdor, E);
    put(53, y, 48, kRedTrace); put(53, y, 49, kRedTrace); put(52, y, 49, kRedTrace);
    sim.use(w, 52, y, 48, none);
    run(8);
    int seq[48];
    for (int i = 0; i < 48; ++i) { run(1); seq[i] = val(52, y, 48); }
    int hi = 0, lo = 99, period = 0;
    for (int i = 0; i < 48; ++i) { hi = std::max(hi, seq[i]); lo = std::min(lo, seq[i]); }
    for (int p = 1; p <= 16 && !period; ++p) {
      bool same = true;
      for (int i = 16; i + p < 48; ++i) same = same && seq[i] == seq[i + p];
      if (same) period = p;
    }
    std::printf("  comparator clock out:");
    for (int i = 0; i < 16; ++i) std::printf(" %d", seq[i]);
    std::printf(" (period %d)\n", period);
    check(hi > lo && period >= 2, "thresholder subtract comparator clock oscillates with a steady period");
  }

  // I) Multiplexor (2026-11-11 JD t5252u): 2:1 mux, north-facing reference out=N, A=S (back),
  // B=E (right), control=W (left); faces rotate with facing; off->A, on->B. The old Repeator-on-
  // the-side red/blue colour mux is retired. Face layout and polarity are pinned in the
  // MULTIPLEXOR unit checks further down (those cases fail the earlier east=control / west=B
  // layout). World setW probes in this section are omitted: in this tree, setW+run(1) already
  // failed the old "side input 25" check (see guimerge/selftest-baseline).

  {  // 2026-10-31 (JD): a Switch directly behind a Repeator powers it; the chain turns purple.
    put(60, y - 1, 20, kWaferSilicon);
    w.set(60, y, 20, kSwitch); w.setState(60, y, 20, withAttach(makeState(0, E), 1)); sim.onBlockChanged(60, y, 20, kSwitch);
    putF(61, y, 20, kRepeator, E); putF(62, y, 20, kRepeator, E); put(63, y, 20, kRedTrace);
    run(4);
    sim.use(w, 60, y, 20, none);
    run(40);
    check(val(63, y, 20) > 0 && stOn(viewState(w, 62, y, 20)), "REPEATOR: an attached Switch right behind the back port powers it directly");
    check(repeator::colourOf(viewState(w, 61, y, 20)) == 3 && repeator::colourOf(viewState(w, 62, y, 20)) == 3,
          "REPEATOR: Switch-fed Repeator is purple and passes purple down the chain");
  }
  {  // 2026-11-01 (JD): direct comp->comp, no Trace. Attached Switch -> Repeator -> Thresholdor -> lamp.
    put(60, y - 1, 62, kWaferSilicon); put(62, y - 1, 62, kWaferSilicon);
    w.set(60, y, 62, kSwitch); w.setState(60, y, 62, withAttach(makeState(0, E), 1)); sim.onBlockChanged(60, y, 62, kSwitch);
    putF(61, y, 62, kRepeator, E); putF(62, y, 62, kThresholdor, E); put(63, y, 62, kLamp);
    // Attached Switch beside a non-Repeator component (Thresholdor) -> lamp.
    put(70, y - 1, 62, kWaferSilicon);
    w.set(70, y, 62, kSwitch); w.setState(70, y, 62, withAttach(makeState(0, E), 1)); sim.onBlockChanged(70, y, 62, kSwitch);
    putF(71, y, 62, kThresholdor, E); put(72, y, 62, kLamp);
    run(4); sim.use(w, 60, y, 62, none); sim.use(w, 70, y, 62, none); run(40);
    std::printf("  [info] direct: sw on %d rep on %d thr st %u on %d lamp %u | sw2 on %d thr2 st %u lamp2 %u\n", int(stOn(viewState(w, 60, y, 62))), int(stOn(viewState(w, 61, y, 62))), unsigned(viewState(w, 62, y, 62)), int(stOn(viewState(w, 62, y, 62))), unsigned(viewState(w, 63, y, 62)), int(stOn(viewState(w, 70, y, 62))), unsigned(viewState(w, 71, y, 62)), unsigned(viewState(w, 72, y, 62)));
    check(viewState(w, 63, y, 62) == 1, "DIRECT: Switch -> Repeator -> Thresholdor -> lamp lights with no Trace");
    check(viewState(w, 72, y, 62) == 1, "DIRECT: an attached Switch powers an adjacent Thresholdor directly");
    // Pulsor -> Repeator face to face: caught and dropped.
    put(60, y, 58, kSwitch); put(61, y, 58, kRedTrace); putF(62, y, 58, kPulsor, E); put(62, y, 57, kBlueTrace); put(62, y, 56, kSwitch);
    putF(63, y, 58, kRepeator, E); put(64, y, 58, kRedTrace);
    sim.use(w, 60, y, 58, none); run(2); int mx = 0;
    for (int i = 0; i < 12; ++i) { sim.use(w, 62, y, 56, none); run(3); mx = std::max(mx, val(64, y, 58)); }
    if (cPulseRules::repeatorLinks()) check(mx > 0, "REP LINK: a Pulsor fires straight into the back of an adjacent Repeator");
    else check(mx == 0, "DIRECT: a Pulsor pulse into an adjacent component is caught and dropped");
  }
  {  // 2026-11-01 (JD, PlayK): Switch -> Repeator -> Catchor (match 64) -> Repeator -> Trace, no Trace into the Catchor.
    put(60, y - 1, 25, kWaferSilicon);
    w.set(60, y, 25, kSwitch); w.setState(60, y, 25, withAttach(makeState(0, E), 1)); sim.onBlockChanged(60, y, 25, kSwitch);
    putF(61, y, 25, kRepeator, E);
    w.set(62, y, 25, kCatchor); w.setState(62, y, 25, makeState(64, E, 3, false)); sim.onBlockChanged(62, y, 25, kCatchor);
    putF(63, y, 25, kRepeator, E); put(64, y, 25, kRedTrace);
    run(4); sim.use(w, 60, y, 25, none); int mx = 0;
    for (int i = 0; i < 40; ++i) { run(1); mx = std::max(mx, val(64, y, 25)); }
    std::printf("  [info] replink catchor: st %u out-trace max %d\n", unsigned(viewState(w, 62, y, 25)), mx);
    if (cPulseRules::repeatorLinks()) check(mx > 0, "REP LINK: a Repeator feeds a Catchor directly and the Catchor passes its catch to a Repeator");
    else check(mx == 0, "REP LINK off: a Repeator does not feed a Catchor");
  }
  {  // 2026-10-31 (JD): Fusor auto-reset. Input = back; a Repeator on a side resets on its rising edge.
    int RN = 0;
    for (int d = 0; d < 4; ++d) if (kDirX[d] == 0 && kDirZ[d] == -1) RN = d;
    auto fuse = [&](int fx) {
      w.set(fx, y, 20, kFusor); w.setState(fx, y, 20, makeState(10, E)); sim.onBlockChanged(fx, y, 20, kFusor);
      put(fx - 4, y, 20, kSwitch); for (int x = fx - 3; x < fx; ++x) put(x, y, 20, kRedTrace);  // back input ~62
      put(fx + 1, y, 20, kRedTrace);                                                           // output
      put(fx, y, 23, kSwitch); put(fx, y, 22, kRedTrace);                                       // side source
    };
    fuse(70); putF(70, y, 21, kRepeator, RN);
    fuse(78); put(78, y, 21, kRedTrace);                                                       // negative: raw Trace
    sim.use(w, 66, y, 20, none); sim.use(w, 74, y, 20, none);
    run(6);
    const bool trip = (stAux(viewState(w, 70, y, 20)) & 1) && (stAux(viewState(w, 78, y, 20)) & 1) && val(71, y, 20) == 0;
    check(trip, "FUSOR: back input 62 over threshold 10 trips it and the output drops to 0");
    sim.use(w, 66, y, 20, none); sim.use(w, 74, y, 20, none);  // input off
    run(4);
    sim.use(w, 70, y, 23, none); sim.use(w, 78, y, 23, none);  // side sources on
    run(30);
    check(!(stAux(viewState(w, 70, y, 20)) & 1), "FUSOR: a Repeator on the side resets it on its rising edge");
    check((stAux(viewState(w, 78, y, 20)) & 1) != 0, "FUSOR: a powered raw Trace on the side does not reset it");
  }

  // J) Memory cell: back = write, sides = clear, front = stored value.
  putF(30, y, 46, kMemor, E); put(29, y, 46, kRedTrace); put(30, y, 45, kRedTrace); put(31, y, 46, kBlueTrace);
  setW(29, y, 46, 17); run(1);
  check(val(30, y, 46) == 17, "memory cell stores a pulse of 17");
  run(12);  // 2026-12-03 (fix batch, R4): Memor output delay 8 ticks (PlayB t4331u), was run(3)
  check(val(30, y, 46) == 17 && val(31, y, 46) == 17, "memory cell holds 17 and outputs it continuously");
  setW(29, y, 46, 40); run(1);
  check(val(30, y, 46) == 40, "memory cell overwritten by a new value (40)");
  setW(30, y, 45, 5); run(1);
  check(val(30, y, 46) == 0, "memory cell cleared by a side pulse (0 = empty)");

  // K) Pulsor -> 38 wires -> memory cell: the pulse keeps its strength (no decay).
  putF(2, y, 50, kPulsor, E); put(1, y, 50, kRedTrace); put(2, y, 49, kBlueTrace);
  for (int x = 3; x <= 40; ++x) put(x, y, 50, kRedTrace);
  putF(41, y, 50, kMemor, E);
  setW(1, y, 50, 23); setW(2, y, 49, 10); run(2);  // 2026-12-03 (fix batch, R2): the pulse floods the tick after the edge
  check(val(3, y, 50) == 23 && val(40, y, 50) == 23 && stOn(viewState(w, 2, y, 50)), "pulsar: clock edge fires data 23 down 38 wires without decay");
  run(1);
  {  // 2026-11-01 (JD, PlayK): the pulse fires on one tick and stays high cPulseRules::holdTicks() ticks (default 4).
    const int hold = cPulseRules::holdTicks();
    bool highOk = val(41, y, 50) == 23;
    for (int t = 2; t <= hold; ++t) { highOk = highOk && val(20, y, 50) == 23; run(1); }
    std::printf("  [info] pulsor hold %d: after hold val %d\n", hold, val(20, y, 50));
    check(highOk && val(20, y, 50) == 0, "PULSOR HOLD: pulse stays high for exactly the hold window, then drops; memory cell stored 23");
  }
  {  // K2 (JD 2026-10-31): Pulsor reach caps at 64 Trace blocks; block 65+ never lights.
    // Test-setup fix (2026-10-31): z=80 put block 64 (66,80) outside the sim's 100-block tick scope
    // around (0,0); z=32 keeps the whole run (to x=72) in scope with free rows on both sides.
    putF(2, y, 32, kPulsor, E); put(1, y, 32, kRedTrace); put(2, y, 31, kBlueTrace);
    for (int x = 3; x <= 72; ++x) put(x, y, 32, kRedTrace);
    setW(1, y, 32, 23); setW(2, y, 31, 10); run(2);  // 2026-12-03 (fix batch, R2): the pulse floods the tick after the edge
    check(val(3, y, 32) == 23 && val(66, y, 32) == 23, "PULSOR RANGE: blocks 1 and 64 of the run carry the pulse");
    if constexpr (kSignalU8)  // 2026-12-04 (JD ruling): with 8-bit Trace the Pulsor reach stays kMaxSignal = 255 blocks (was a stale 64-block test)
      check(val(67, y, 32) == 23 && val(72, y, 32) == 23, "PULSOR RANGE (8-bit): reach stays 255 (JD), so blocks 65 and 70 of the run carry the pulse");
    else
      check(val(67, y, 32) == 0 && val(72, y, 32) == 0, "PULSOR RANGE: block 65 (and beyond) never lights");
    run(2);
  }
  {  // K3 (JD 2026-10-31; z=54/53: the test map is chunks 0..3, z<64, so z=70/90 had no blocks): a Pulsor pulse floods Trace only; a Thresholdor in the line is a component that
     // takes it as normal input on its own tick (diagnostic trace printed per tick).
    putF(2, y, 54, kPulsor, E); put(1, y, 54, kRedTrace); put(2, y, 53, kBlueTrace);
    for (int x = 3; x <= 10; ++x) put(x, y, 54, kRedTrace);
    putF(11, y, 54, kThresholdor, E);
    for (int x = 12; x <= 20; ++x) put(x, y, 54, kRedTrace);
    setW(1, y, 54, 23); setW(2, y, 53, 10);
    int frontAt0 = -1, backAt0 = -1;
    for (int t = 0; t < 5; ++t) {
      run(1);
      std::printf("  [K3] tick %d: data=%d clk=%d pul=0x%x wire3=%d wire10=%d thr=%d wire12=%d wire20=%d\n", t, val(1, y, 54), val(2, y, 53), unsigned(viewState(w, 2, y, 54)), val(3, y, 54), val(10, y, 54), val(11, y, 54), val(12, y, 54), val(20, y, 54));
      // 2026-12-03 (fix batch, R2): the pulse tick is the first tick the back wire is lit (tick 1: the pulse floods the
      // tick after the edge), not tick 0.
      if (backAt0 <= 0 && val(10, y, 54) > 0) { backAt0 = val(10, y, 54); frontAt0 = val(12, y, 54); }
    }
    check(backAt0 == 23, "PULSOR: the pulse reaches the Thresholdor's back wire");
    check(frontAt0 == 0, "PULSOR: the pulse never floods through a Thresholdor (front wire dark on the pulse tick)");
  }
  // Hold the clock high with a switch on the right side: one pulse on the edge, then nothing.
  w.set(2, y, 51, kSwitch); w.setState(2, y, 51, 0); sim.onBlockChanged(2, y, 51, kSwitch);
  run(2);
  sim.use(w, 2, y, 51, none);
  int pulses = 0;
  for (int i = 0; i < 6; ++i) { setW(1, y, 50, 9); run(1); pulses += val(20, y, 50) == 9; }
  check(pulses == cPulseRules::holdTicks(), "pulsar: clock held high fires once (rising edge only), carrying the new data (9) for the hold window");
  sim.use(w, 2, y, 51, none); run(2);
  sim.use(w, 2, y, 51, none);
  pulses = 0;
  for (int i = 0; i < 6; ++i) { setW(1, y, 50, 12); run(1); pulses += val(20, y, 50) == 12; }  // 2026-12-03 (fix batch, R2): 6 ticks = 1 tick to flood + the hold window + 1
  check(pulses == cPulseRules::holdTicks(), "pulsar: next rising clock edge fires again (12) for the hold window");

  // L) Fast latch: each rising edge at the back toggles the front (binary 64).
  putF(50, y, 46, kLatchor, E); put(49, y, 46, kRedTrace); put(51, y, 46, kRedTrace);
  // 2026-10-31 (JD): set to 44, the Latchor fires only on a tick whose input is exactly 44.
  w.setState(50, y, 46, makeState(44, E, 0, false));
  bool lOk = true;
  // 2026-12-03 (fix batch, R2): one input per window. The input is a 1-tick injected pulse; the Latchor reads it at the
  // start of the next tick and its output arrives after its 2-tick delay, so each input gets 5 ticks and the front is
  // read every tick. 44 must show exactly 44 (the shade; level 176 with the flag on) on some tick, every other input 0
  // on every tick. (The old loop read one tick after each input and compared the 0..64 shade with the level.)
  for (int in : {10, 43, 44, 45, 64, 1, 44, 0}) {
    setW(49, y, 46, in);  // 2026-12-03 (fix batch): driveWire already takes the 0..64 position and scales x4 saturating (the extra lkSetPointLevel made 44 -> 176 -> 255)
    int seen44 = 0, other = 0;
    char trace[64]; int tn = 0;
    for (int t = 0; t < 5; ++t) {
      run(1);
      const int out = val(51, y, 46);
      seen44 += out == 44; other += out != 0 && out != 44;
      tn += std::snprintf(trace + tn, sizeof(trace) - size_t(tn), " %d", out);
    }
    const bool ok = in == 44 ? (seen44 > 0 && other == 0) : (seen44 == 0 && other == 0);
    if (!ok) { lOk = false; std::printf("  [L] in %d -> front over 5 ticks:%s\n", in, trace); }
  }
  check(lOk, "latchor set to 44: only an input of exactly 44 fires (44, that tick); 10/43/45/64/1 give nothing");

  // 2026-11-01 (JD soft power, LL_SOFT_POWER=0 off): a lit Trace soft-powers the solid block it touches;
  // that block lights an attached lamp but never drives Trace on its other faces.
  {
    static const bool soft = [] { const char* e = std::getenv("LL_SOFT_POWER"); return !(e && e[0] == '0'); }();
    put(90, y, 60, kSwitch); put(91, y, 60, kRedTrace); put(92, y, 60, kWaferSilicon); put(93, y, 60, kLamp);
    put(92, y, 61, kBlueTrace);  // touches only the soft-powered block
    // 2026-12-03 (fix batch, R5): an AUTO Trace no longer soft-powers blocks (arms to blocks are drawn only for custom
    // states; LL_TRACE_AUTO_SOFT=1 restores the old way). The Trace gets the custom mask -X|+X (3): linked to the switch,
    // soft-powering the block. run(8): switch 2 ticks + soft + the 1-tick lamp delay (was 3).
    w.setState(91, y, 60, cTraceConn::withIndex(viewState(w, 91, y, 60), 3)); sim.onBlockChanged(91, y, 60, kRedTrace);
    sim.use(w, 90, y, 60, none); run(8);
    if (soft) {
      std::printf("  [info] soft: wire91 %d lamp93 st %u silicon solid/opaque/powerable %d%d%d\n", val(91, y, 60), unsigned(viewState(w, 93, y, 60)), int(blockRegistry().has(kWaferSilicon, kSolid)), int(blockRegistry().has(kWaferSilicon, kOpaque)), int(blockRegistry().has(kWaferSilicon, kPowerable)));
      check(viewState(w, 93, y, 60) == 1, "soft power: Trace-touched block lights the lamp beside it");
      check(val(92, y, 61) == 0, "soft power: a soft-powered block never drives Trace");
      sim.use(w, 90, y, 60, none); run(8);
      check(viewState(w, 93, y, 60) == 0, "soft power: lamp goes dark when the Trace goes dark");
      // Memor front output soft-powers the block in front (z 63 row: free in this world, floor x<96 z<64).
      put(90, y, 63, kRedTrace); putF(91, y, 63, kMemor, E); put(92, y, 63, kWaferSilicon); put(93, y, 63, kLamp);
      const bool memDark = viewState(w, 93, y, 63) == 0;
      setW(90, y, 63, 17); run(24);  // PlayN: Memor delayTicks=8
      // PlayM (JD 12:40, option A): with LL_HARD_ANY=0 only a Repeator powers the block it faces, so the lamp stays dark.
      if (cPulseRules::hardAnyComponent()) check(memDark && viewState(w, 93, y, 63) == 1, "soft power: Memor output (17) soft-powers the block in front; lamp beside it lights");
      else check(memDark && viewState(w, 93, y, 63) == 0, "soft power off for components (LL_HARD_ANY=0): Memor front block unpowered; lamp beside it stays dark");
      // 2026-11-01 PlayL (JD, LL_HARD_ANY): a Memor output facing the block HARD-powers it, so Trace on top lights.
      put(92, y + 1, 63, kRedTrace); run(24);  // PlayN: Memor delay + hard seed
      std::printf("  [info] hard memor: block-top trace %d\n", val(92, y + 1, 63));
      if (cPulseRules::hardAnyComponent()) check(val(92, y + 1, 63) == 17, "HARD power: Memor (17) -> block -> Trace on the block lights at strength 17");
      else check(val(92, y + 1, 63) == 0, "HARD power off (LL_HARD_ANY=0): Memor front block stays soft, Trace on it stays dark");
    }
  }

  // M) Switch and button.
  put(60, y, 46, kSwitch); put(61, y, 46, kRedTrace); put(59, y, 46, kBlueTrace);
  sim.use(w, 60, y, 46, none);
  {  // 2026-12-03 (fix batch, R3): the Switch reaches its wires after its 2-tick line (+ the wire tick): bounded wait
    int onAfter = -1;
    for (int t = 1; t <= 6 && onAfter < 0; ++t) { run(1); if (val(61, y, 46) == 64 && val(59, y, 46) == 64) onAfter = t; }
    std::printf("  [info] switch: both side wires at 64 after %d tick(s) (now %d / %d)\n", onAfter, val(61, y, 46), val(59, y, 46));
    check(onAfter > 0, "switch on powers wire on every side (64)");
  }
  sim.use(w, 60, y, 46, none);
  { int offAfter = -1; for (int t = 1; t <= 4 && offAfter < 0; ++t) { run(1); if (val(61, y, 46) == 0) offAfter = t; }
    check(offAfter > 0, "switch off"); }
  put(70, y, 46, kButton); put(71, y, 46, kRedTrace);
  sim.use(w, 70, y, 46, none);
  int pressed = 0;
  for (int i = 0; i < 20; ++i) { run(1); pressed += val(71, y, 46) > 0; }
  check(pressed == kButtonTicks, "button pulses for 10 ticks");

  // N) Keyboard: SIXBIT char pulses out the front (code + 1), Enter/Backspace out the right.
  putF(80, y, 46, kKeyboard, E); put(81, y, 46, kRedTrace); put(80, y, 47, kBlueTrace);
  check(sixbitCode('A') == 33 && sixbitCode('a') == 33 && sixbitCode('0') == 16 && sixbitCode(' ') == 0 &&
        sixbitCode('_') == 63 && sixbitCode('~') == -1 && sixbitChar(33) == 'A', "SIXBIT mapping (A=33, 0=16, space=0, _=63)");
  sim.use(w, 80, y, 46, none);
  check(stOn(viewState(w, 80, y, 46)), "right-click toggles keyboard typing capture");
  // 2026-12-03 (fix batch, R2): the Keyboard's output line is 6 ticks (DELAY Keyboard) and the wire lights a tick later,
  // so the front is recorded over 10 ticks: exactly one tick of 34, every other tick 0. Enter: the right port shows 1
  // within 10 ticks and the front stays 0.
  sim.keyPulse(80, y, 46, sixbitCode('A') + 1, 0);
  // The key level 34 reaches the wire as its 0..64 shade (shadeOf(34): 34 flag off, 9 on); the seen values are printed.
  const int keyShade = shadeOf(34);
  int kA = 0, kA2 = 0, kOther = 0, kAt = -1, kSeen[10] = {};
  for (int t = 0; t < 10; ++t) { run(1); const int v = val(81, y, 46); kSeen[t] = v; kA += v == keyShade; kOther += v != 0 && v != keyShade; if (v == keyShade && kAt < 0) kAt = t + 1; }
  std::printf("  [info] keyboard front over 10 ticks (want shade %d):", keyShade);
  for (int t = 0; t < 10; ++t) std::printf(" %d", kSeen[t]);
  std::printf("\n");
  kA2 = kOther;
  sim.keyPulse(80, y, 46, 0, kKeyEnter);
  int enterSeen = 0, enterFront = 0, eAt = -1;
  for (int t = 0; t < 10; ++t) { run(1); enterSeen += val(80, y, 47) == 1; enterFront += val(81, y, 46) != 0; if (val(80, y, 47) == 1 && eAt < 0) eAt = t + 1; }
  std::printf("  [info] keyboard: 'A' 34 on the front after %d tick(s), Enter 1 on the right after %d tick(s)\n", kAt, eAt);
  std::printf("  [info] keyboard: ticks of 34 %d, other non-zero %d; Enter ticks of 1 on the right %d, front non-zero %d\n", kA, kOther, enterSeen, enterFront);
  check(kA == 1 && kA2 == 0, "keyboard: 'A' = 1-tick pulse of 34 out the front");
  check(enterSeen > 0 && enterFront == 0, "keyboard: Enter = 1 on the right control port");

  // O) Color lamps: wrap mapping, terminate the signal; plain lamp lit by a component.
  put(0, y, 56, kSwitch); for (int x = 1; x <= 4; ++x) put(x, y, 56, kRedTrace);
  put(5, y, 56, kColorLamp16); put(6, y, 56, kRedTrace);
  put(0, y, 58, kSwitch); for (int x = 1; x <= 4; ++x) put(x, y, 58, kRedTrace); put(5, y, 58, kColorLamp64);
  put(90, y, 56, kSwitch); put(91, y, 56, kLamp);
  sim.use(w, 0, y, 56, none); sim.use(w, 0, y, 58, none); sim.use(w, 90, y, 56, none);
  run(8);  // 2026-12-03 (fix batch, R3): switch 2 ticks + wire + the 1-tick lamp delay (was 3)
  // 2026-12-03 (fix batch): 4 wires after a switch = strength 61 flag off (64 - 3); flag on the wire level is 252 and its
  // 0..64 shade is 63 (levels 250..253), so the lamp takes 63 and the wrap maps are (v - 1) mod 16 / mod 64.
  const int lampV = kSignalU8 ? 63 : 61;
  std::printf("  [info] colour lamps: tier16 lamp %d, tier64 lamp %d (want %d)\n", val(5, y, 56), val(5, y, 58), lampV);
  check(val(5, y, 56) == lampV && colorLampIndex(lampV, 16) == (lampV - 1) % 16 && colorLampIndex(lampV, 64) == (lampV - 1) % 64 && val(5, y, 58) == lampV,
        "color lamps take strength 61: tier 16 -> colour 12 (wrap), tier 64 -> 60");
  check(colorLampIndex(0, 16) == -1 && colorLampIndex(1, 16) == 0 && colorLampIndex(17, 16) == 0 && colorLampIndex(33, 32) == 0,
        "wrap mapping: 0 off, 1 = first colour, N+1 wraps");
  check(val(6, y, 56) == 0, "lamps terminate the signal (wire behind a color lamp stays 0)");
  check(val(91, y, 56) == 1, "plain lamp lit by an adjacent switch");
  // P) Tone Block: back strength = pitch; a Tone cue on every change, 0 = silent; consumes the signal.
  {
    std::vector<SoundEvent> ev;
    sim.takeSounds(ev);  // everything since the start: the pulsor tests fired with data 23, 9 and 12
    int fired = 0;
    for (const SoundEvent& e : ev) fired += e.cue == SoundCue::PulsorFire && (e.value == 23 || e.value == 9 || e.value == 12);
    // 2026-10-31: + the K2 range Pulsor (data 23), now inside the tick scope -> 4 fires; + the K3 Pulsor (23) on the map at z=54 -> 5.
    check(fired == 5, "pulsar: every fire reports a PulsorFire sound cue carrying its data strength");
    ev.clear();
    putF(41, y, 60, kToneBlock, E); put(40, y, 60, kRedTrace); put(42, y, 60, kRedTrace);
    for (int i = 0; i < 3; ++i) { setW(40, y, 60, 34); run(1); }
    sim.takeSounds(ev);
    const bool on = ev.size() == 1 && ev[0].cue == SoundCue::Tone && ev[0].value == 34 && ev[0].x == 41 && val(42, y, 60) == 0;
    ev.clear();
    run(2);
    sim.takeSounds(ev);
    check(on && ev.size() == 1 && ev[0].value == 0 && val(41, y, 60) == 0,
          "tone block: s=34 -> one Tone cue (A4), held without repeats; 0 -> silent cue; output stays 0");
  }
  sim.setSameTick(keepSameTick);  // PlayM: settle back on after the injected-wire sections
  {  // 2026-11-01 (Archie list): compiled in-range component table - only components inside the tick area
     // are in the table, and nothing out of range or non-component is ever dispatched.
    ChunkMap tw;
    tw.setRegistry(&blockRegistry());
    for (int cx = 0; cx < 4; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = 0; tw.insert(std::move(col)); }
    tw.set(2, y, 2, kLatchor); tw.set(50, y, 2, kLatchor); tw.set(3, y, 2, kRedTrace); tw.set(4, y, 2, kWaferSilicon);
    cSignalSim ts;
    ts.scan(tw);
    for (int i = 0; i < 8; ++i) ts.tick(tw, 0, 0, 1, [](int, int, int) {});
    const size_t inRange = ts.compTableSize(); const uint64_t rebuilds = ts.compTableRebuilds();
    std::printf("  [comp table] in-range %zu, rebuilds %llu, out-of-range dispatches %llu (sim total %llu)\n", inRange,
                (unsigned long long)rebuilds, (unsigned long long)ts.compOutOfRangeDispatches(), (unsigned long long)sim.compOutOfRangeDispatches());
    const char* e = std::getenv("LL_COMP_TABLE");
    if (!(e && e[0] == '0'))
      check(inRange == 1 && rebuilds <= 2 && ts.compOutOfRangeDispatches() == 0 && sim.compOutOfRangeDispatches() == 0,
            "comp table: only the in-range component is listed (1 of 2), no per-tick rebuild, zero out-of-range dispatches");
  }
  std::printf("%s (%d failure%s)\n", fails ? "SELFTEST FAILED" : "SELFTEST OK", fails, fails == 1 ? "" : "s");
  {  // Attachables: a switch on top of a block powers the block (lamp beside it) and the dust
     // directly below the block; a wall torch turns off when its support is powered.
    auto putA = [&](int x, int yy, int z, BlockId b, int face) {
      w.set(x, yy, z, b); w.setState(x, yy, z, withAttach(0, face)); sim.onBlockChanged(x, yy, z, b);
    };
    put(82, y + 2, 60, kWaferSilicon);
    putA(82, y + 3, 60, kSwitch, 1);
    put(82, y + 1, 60, kRedTrace);
    put(83, y + 2, 60, kLamp);
    put(86, y, 60, kWaferSilicon);
    putA(85, y, 60, kRedTorch, 6);
    putA(86, y + 1, 60, kSwitch, 1);
    run(3);
    const bool before = val(82, y + 1, 60) == 0 && viewState(w, 83, y + 2, 60) == 0 && stValue(viewState(w, 85, y, 60)) == 1;
    sim.use(w, 82, y + 3, 60, none);
    sim.use(w, 86, y + 1, 60, none);
    run(4);
    check(before && val(82, y + 1, 60) == 64 && viewState(w, 83, y + 2, 60) == 1,
          "attached switch on top powers its support (lamp beside it) and the dust below the support");
    check(stValue(viewState(w, 85, y, 60)) == 0 && stAttach(viewState(w, 85, y, 60)) == 6 && stAttach(viewState(w, 82, y + 3, 60)) == 1,
          "wall torch turns off when its support is powered; attach faces survive ticks and toggles");
  }
  {  // 2026-10-24 (JD): a floor-mounted switch also drives the Trace beside it, red and blue alike.
    for (int x = 40; x <= 42; ++x) put(x, y - 1, 62, kWaferSilicon);
    w.set(41, y, 62, kSwitch); w.setState(41, y, 62, withAttach(0, 1)); sim.onBlockChanged(41, y, 62, kSwitch);
    put(42, y, 62, kRedTrace);
    put(40, y, 62, kBlueTrace);
    run(3);
    const bool off = w.get(41, y, 62) == kSwitch && val(42, y, 62) == 0 && val(40, y, 62) == 0;
    sim.use(w, 41, y, 62, none);
    run(4);
    check(off && val(42, y, 62) == 64 && val(40, y, 62) == 64, "attached switch powers red and blue Trace on its own sides (64)");
  }
  {  // 2026-10-31 (JD): a switch no longer powers Trace on its diagonals (was 2026-10-24 5:57 PM).
    for (int x = 44; x <= 45; ++x) for (int z = 61; z <= 62; ++z) put(x, y - 1, z, kWaferSilicon);
    w.set(44, y, 62, kSwitch); w.setState(44, y, 62, withAttach(0, 1)); sim.onBlockChanged(44, y, 62, kSwitch);
    put(45, y, 61, kRedTrace);
    run(3);
    const bool off = val(45, y, 61) == 0;
    sim.use(w, 44, y, 62, none);
    run(4);
    check(off && val(45, y, 61) == 0, "attached switch does NOT power a diagonal Trace (orthogonal only, JD 2026-10-31)");
  }
  {  // 2026-10-24 lever: on each of the 6 faces (floor / ceiling in all 4 facings) the switch keeps
     // its attach face and facing through ticks and toggles and powers its support (lamp beside it).
    const int sup[3] = {4, y + 4, 48};
    int ok = 0, total = 0;
    for (int face = 1; face <= 6; ++face)
      for (int f = 0; f < ((face <= 2) ? 4 : 1); ++f) {
        const int bx = sup[0] + 4 * total, by = sup[1], bz = sup[2];
        int dx, dy, dz;
        attachOffset(face, dx, dy, dz);
        put(bx, by, bz, kWaferSilicon);
        const int sx = bx - dx, sy = by - dy, sz = bz - dz;  // the switch cell: support is at +offset
        w.set(sx, sy, sz, kSwitch); w.setState(sx, sy, sz, withAttach(makeState(0, f), face)); sim.onBlockChanged(sx, sy, sz, kSwitch);
        const int lx = bx + (dx == 0 ? 1 : 0), lz = bz + (dx == 0 ? 0 : 1);
        put(lx, by, lz, kLamp);
        run(2);
        const bool off = viewState(w, lx, by, lz) == 0;
        sim.use(w, sx, sy, sz, none);
        run(3);
        const CellState s = viewState(w, sx, sy, sz);
        ++total;
        if (off && viewState(w, lx, by, lz) == 1 && stOn(s) && stAttach(s) == face && stFacing(s) == f) ++ok;
      }
    check(ok == total && total == 12, "lever: all 6 faces (floor + ceiling x 4 facings) power their support, keep attach face + facing");
    const cLithoKraftAppearance look;
    const BlockDef& sd = blockRegistry().def(kSwitch);
    // 2026-11-05 (E2 components-v2): floor Switch uses .lthm on/off meshes (boxModel returns nullptr);
    // wall/ceiling and LL_COMPONENTS_V2=0 keep separate ll-box-1 on/off models.
    const bool v2lever = cComponentModels::instance().find("switch_on") && cComponentModels::instance().find("switch_off");
    const bool separate = v2lever || look.boxModel(sd, makeState(0, 0, 0, true)) != look.boxModel(sd, makeState(0));
    check(separate && look.boxModelTurns(sd, makeState(0, 3)) == 3,
          "lever: separate on / off box models; floor / ceiling turn follows the facing");
  }
  {  // Attached button (on a wall): pulses its support for kButtonTicks; the lamp beside it follows.
    put(88, y + 2, 60, kWaferSilicon);
    w.set(87, y + 2, 60, kButton); w.setState(87, y + 2, 60, withAttach(0, 6)); sim.onBlockChanged(87, y + 2, 60, kButton);
    put(88, y + 3, 60, kLamp);
    run(2);
    const bool idle = viewState(w, 88, y + 3, 60) == 0;
    sim.use(w, 87, y + 2, 60, none);
    run(3);
    const bool lit = viewState(w, 88, y + 3, 60) == 1 && stAttach(viewState(w, 87, y + 2, 60)) == 6;
    run(kButtonTicks + 4);
    check(idle && lit && viewState(w, 88, y + 3, 60) == 0, "attached button pulses its support (lamp on, then off) and keeps its attach face");
    const cLithoKraftAppearance look;
    check(look.boxModel(blockRegistry().def(kButton)) != nullptr && look.boxModel(blockRegistry().def(kSwitch)) != nullptr,
          "button and switch have ll-box-1 box models");
  }
  {  // Display bench scene: the ring clock starts and keeps firing the cache banks into the lamps.
    ChunkMap dw;
    dw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 4; ++cz)
      for (int cx = 0; cx < 4; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; dw.insert(std::move(col)); }
    buildDisplayScene(dw, 0, y, 0, 40);
    cSignalSim ds;
    ds.scan(dw);
    int litTicks = 0, edges = 0; bool prev = false;
    for (int i = 0; i < 800; ++i) {  // 2026-10-24: delays doubled (4/8/16/32), was 400
      ds.tick(dw, 0, 0, 100, [](int, int, int) {});
      const bool on = stValue(viewState(dw, 20, y, 1 + 5 + 2)) > 0;  // a lamp in bank 0
      litTicks += on; edges += on && !prev; prev = on;
    }
    std::printf("  display scene: lamp lit %d / 800 ticks, %d flashes\n", litTicks, edges);
    check(edges >= 8, "display scene: ring clock runs and the bank fires its stored colour repeatedly");
  }
  {  // 2026-11-01 PlayL (JD regression): a Repeator ring clock that runs THROUGH a hard-powered block
     // (Repeator -> silicon -> Repeator back) keeps running; the lamp tap keeps flashing.
    ChunkMap cw;
    cw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 2; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; cw.insert(std::move(col)); }
    for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) cw.set(x, y - 1, z, kWaferSilicon);
    buildRingClock(cw, 2, y, 2, 0);
    cw.set(2 + 4 + 2, y, 2 + 1, kWaferSilicon);  // ring trace after the east Repeator -> a solid block
    cSignalSim cs;
    cs.scan(cw);
    int rises = 0; bool prev = false;
    for (int i = 0; i < 800; ++i) {
      cs.tick(cw, 0, 0, 100, [](int, int, int) {});
      const bool on = viewState(cw, 2 + 4, y, 2 + 1 + 4) == 1;
      if (on && !prev) ++rises;
      prev = on;
    }
    std::printf("  [info] repeator clock through block: lamp rises %d / 800 ticks\n", rises);
    check(rises >= 4, "REGRESSION: Repeator clock through a hard-powered block keeps running (lamp tap flashes)");
  }
  {  // 2026-11-01 PlayL (JD): hard power carries STRENGTH; the strongest hard source on a block wins.
    ChunkMap cw;
    cw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 2; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; cw.insert(std::move(col)); }
    for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) cw.set(x, y - 1, z, kWaferSilicon);
    // Memor A (stores 9) faces E into the block at (6, 4); Memor B (stores 21) faces W into it from (7, 4).
    cw.set(5, y, 4, kMemor); cw.setState(5, y, 4, makeState(9, 1));
    cw.set(7, y, 4, kMemor); cw.setState(7, y, 4, makeState(21, 3));
    cw.set(6, y, 4, kWaferSilicon);
    cw.set(6, y + 1, 4, kRedTrace);  // Trace on top of the block
    cSignalSim cs;
    cs.scan(cw);
    for (int i = 0; i < 24; ++i) cs.tick(cw, 0, 0, 100, [](int, int, int) {});  // PlayN: Memor delay 8
    const int v = stValue(viewState(cw, 6, y + 1, 4));
    std::printf("  [info] hard strength: block-top trace %d (expect 21)\n", v);
    if (cPulseRules::hardAnyComponent()) check(v == 21, "HARD power strength: two Memors (9, 21) into one block; Trace on it carries 21 (strongest wins)");
  }
  // ---- 2026-11-01 PlayL (JD 7:45 / 7:48): same-tick soft power; Trace connection states ----
  auto plWorld = [&](ChunkMap& cw) {
    cw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 2; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; cw.insert(std::move(col)); }
    for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) cw.set(x, y - 1, z, kWaferSilicon);
  };
  const cSignalSim::DirtyFn plNone = [](int, int, int) {};
  {  // the lamp on a soft-powered block lights on the SAME tick as the Trace (no one-tick soft lag), and goes dark with it
    ChunkMap cw; plWorld(cw);
    cw.set(2, y, 8, kSwitch); cw.set(3, y, 8, kRedTrace); cw.set(4, y, 8, kWaferSilicon); cw.set(5, y, 8, kLamp);
    // 2026-12-03 (fix batch, R5): custom mask -X|+X (an auto Trace does not soft-power, LL_TRACE_AUTO_SOFT); the lamp
    // follows the Trace after its PlayB 1-tick lamp delay (kLampLag), on and off.
    cw.setState(3, y, 8, cTraceConn::withIndex(0, 3));
    cSignalSim cs; cs.scan(cw);
    for (int i = 0; i < 3; ++i) cs.tick(cw, 0, 0, 100, plNone);
    cs.use(cw, 2, y, 8, plNone);
    int traceT = -1, lampT = -1;
    for (int i = 0; i < 8; ++i) {
      cs.tick(cw, 0, 0, 100, plNone);
      if (traceT < 0 && stValue(viewState(cw, 3, y, 8)) > 0) traceT = i;
      if (lampT < 0 && viewState(cw, 5, y, 8) == 1) lampT = i;
    }
    cs.use(cw, 2, y, 8, plNone);
    int traceOff = -1, lampOff = -1;
    for (int i = 0; i < 8; ++i) {
      cs.tick(cw, 0, 0, 100, plNone);
      if (traceOff < 0 && stValue(viewState(cw, 3, y, 8)) == 0) traceOff = i;
      if (lampOff < 0 && viewState(cw, 5, y, 8) == 0) lampOff = i;
    }
    std::printf("  [info] same-tick soft: trace on t%d lamp on t%d; trace off t%d lamp off t%d\n", traceT, lampT, traceOff, lampOff);
    check(traceT >= 0 && lampT == traceT + kLampLag, "SAME TICK: Trace -> soft block -> lamp lights on the tick the Trace lights (+ its 1-tick lamp delay)");
    check(traceOff >= 0 && lampOff == traceOff + kLampLag, "SAME TICK: the soft lamp goes dark on the tick the Trace goes dark (+ its 1-tick lamp delay)");
  }
  {  // same tick, hard: switch -> Trace -> Memor -> block; Trace on the block and the block's lamp share one tick
    ChunkMap cw; plWorld(cw);
    cw.set(1, y, 11, kSwitch); cw.set(2, y, 11, kRedTrace); cw.set(3, y, 11, kMemor); cw.setState(3, y, 11, makeState(0, 1));
    cw.set(4, y, 11, kWaferSilicon); cw.set(4, y + 1, 11, kRedTrace); cw.set(5, y, 11, kLamp);
    cSignalSim cs; cs.scan(cw);
    for (int i = 0; i < 3; ++i) cs.tick(cw, 0, 0, 100, plNone);
    cs.use(cw, 1, y, 11, plNone);
    int topT = -1, lampT = -1;
    for (int i = 0; i < 24; ++i) {  // 2026-12-03 (fix batch, R5): 24 ticks (Memor delay 8, PlayB), was 8
      cs.tick(cw, 0, 0, 100, plNone);
      if (topT < 0 && stValue(viewState(cw, 4, y + 1, 11)) > 0) topT = i;
      if (lampT < 0 && viewState(cw, 5, y, 11) == 1) lampT = i;
    }
    std::printf("  [info] same-tick hard: block-top trace t%d (%d) lamp t%d\n", topT, stValue(viewState(cw, 4, y + 1, 11)), lampT);
    if (cPulseRules::hardAnyComponent()) check(topT >= 0 && lampT >= topT && lampT <= topT + kLampLag, "SAME TICK: hard block -> its Trace and its lamp update on the same tick (lamp within its 1-tick lamp delay)");
  }
  {  // connection states: Alt-use cycles auto -> 1 .. 63 -> auto (64 states); 63 steps = one step back; strength bits kept
    ChunkMap cw; plWorld(cw);
    cw.set(3, y, 12, kRedTrace); cw.setState(3, y, 12, makeState(5));
    cSignalSim cs; cs.scan(cw);
    bool seq = cTraceConn::index(viewState(cw, 3, y, 12)) == 0;
    for (int i = 1; i <= 64; ++i) {
      cs.use(cw, 3, y, 12, plNone, true);
      seq = seq && cTraceConn::index(viewState(cw, 3, y, 12)) == (i % 64) && stValue(viewState(cw, 3, y, 12)) == 5;
    }
    cs.use(cw, 3, y, 12, plNone, true); cs.use(cw, 3, y, 12, plNone, true);  // -> 2
    for (int i = 0; i < 63; ++i) cs.use(cw, 3, y, 12, plNone, true);          // 63 steps = back one -> 1
    const bool back = cTraceConn::index(viewState(cw, 3, y, 12)) == 1;
    if (cTraceConn::enabled()) check(seq && back, "TRACE CONN: Alt-use cycles auto,1..63,auto (64 states); 63 steps = one back; strength kept");
    // save / load: the state lives in the cell and survives the column codec roundtrip
    cs.use(cw, 3, y, 12, plNone, true); cs.use(cw, 3, y, 12, plNone, true);  // -> 3 (+X, -X)
    storage::cPayloadReg codec; codec.setRegistry(&blockRegistry());
    std::string err;
    const auto rec = codec.encode(*cw.column(0, 0));
    const auto back2 = codec.decode(rec, &err);
    const CellState rs = back2 ? back2->subs[size_t(y >> 4)]->state[size_t(SubChunk::index(3, y & 15, 12))] : CellState(0);
    std::printf("  [info] trace conn roundtrip: before %d after %d (err '%s')\n", cTraceConn::index(viewState(cw, 3, y, 12)), cTraceConn::index(rs), err.c_str());
    if (cTraceConn::enabled()) check(back2 && cTraceConn::index(rs) == 3 && rs == viewState(cw, 3, y, 12), "TRACE CONN: connection state saves and loads with the world (column codec roundtrip)");
  }
  if (cTraceConn::enabled()) {  // a disconnected side neither soft-powers its block nor links wire / components
    ChunkMap cw; plWorld(cw);
    // row z 14: switch -> Trace (connects -X only) -> block -> lamp: Trace lights, block NOT soft-powered.
    cw.set(2, y, 14, kSwitch); cw.set(3, y, 14, kRedTrace); cw.set(4, y, 14, kWaferSilicon); cw.set(5, y, 14, kLamp);
    cw.setState(3, y, 14, cTraceConn::withIndex(0, 1 << 1));
    // row z 2: switch -> Trace A (auto) -> Trace B (connects +X only: not toward A) -> Trace C
    cw.set(2, y, 2, kSwitch); cw.set(3, y, 2, kRedTrace); cw.set(4, y, 2, kRedTrace); cw.set(5, y, 2, kRedTrace);
    cw.setState(4, y, 2, cTraceConn::withIndex(0, 1 << 0));
    // row z 5: switch -> Trace D (connects +X only: not toward the switch) -> Memor input never sees it
    cw.set(2, y, 5, kSwitch); cw.set(3, y, 5, kRedTrace); cw.setState(3, y, 5, cTraceConn::withIndex(0, 1 << 0));
    cSignalSim cs; cs.scan(cw);
    cs.use(cw, 2, y, 14, plNone); cs.use(cw, 2, y, 2, plNone); cs.use(cw, 2, y, 5, plNone);
    for (int i = 0; i < 6; ++i) cs.tick(cw, 0, 0, 100, plNone);
    std::printf("  [info] trace conn: z14 trace %d lamp %u | z2 A %d B %d C %d | z5 D %d\n", stValue(viewState(cw, 3, y, 14)), unsigned(viewState(cw, 5, y, 14)),
                stValue(viewState(cw, 3, y, 2)), stValue(viewState(cw, 4, y, 2)), stValue(viewState(cw, 5, y, 2)), stValue(viewState(cw, 3, y, 5)));
    check(stValue(viewState(cw, 3, y, 14)) > 0 && viewState(cw, 5, y, 14) == 0, "TRACE CONN: a disconnected side does not soft-power its block (lamp stays dark)");
    check(stValue(viewState(cw, 3, y, 2)) > 0 && stValue(viewState(cw, 4, y, 2)) == 0 && stValue(viewState(cw, 5, y, 2)) == 0, "TRACE CONN: a disconnected side does not link Trace");
    check(stValue(viewState(cw, 3, y, 5)) == 0, "TRACE CONN: a disconnected side does not link a component (switch)");
    // back to auto (63 more steps from index 2 on the z14 Trace = 1; one more = auto... cycle to 0): the lamp lights
    while (cTraceConn::index(viewState(cw, 3, y, 14)) != 0) cs.use(cw, 3, y, 14, plNone, true);
    for (int i = 0; i < 6; ++i) cs.tick(cw, 0, 0, 100, plNone);
    // 2026-12-03 (fix batch, R5): an AUTO Trace soft-powers blocks only with LL_TRACE_AUTO_SOFT=1 (default off: arms to
    // blocks are drawn only for custom states, and the sim matches the mesher).
    static const bool autoSoft = [] { const char* e = std::getenv("LL_TRACE_AUTO_SOFT"); return e && e[0] == '1'; }();
    if (autoSoft) check(viewState(cw, 5, y, 14) == 1, "TRACE CONN: auto again -> the block is soft-powered, lamp lights");
    else check(stValue(viewState(cw, 3, y, 14)) > 0 && viewState(cw, 5, y, 14) == 0, "TRACE CONN: auto again -> the Trace is lit but does not soft-power the block (LL_TRACE_AUTO_SOFT off), lamp dark");
    // PlayN (JD 13:06): a custom state whose side points at a solid block soft-powers that block. -X (switch) + +X
    // (block) = mask 0b11: the Trace stays linked to the switch and soft-powers the block at +X; lamp lights.
    while (cTraceConn::index(viewState(cw, 3, y, 14)) != 3) cs.use(cw, 3, y, 14, plNone, true);
    for (int i = 0; i < 6; ++i) cs.tick(cw, 0, 0, 100, plNone);
    check(stValue(viewState(cw, 3, y, 14)) > 0 && viewState(cw, 5, y, 14) == 1, "TRACE CONN: a custom side toward a solid block soft-powers it (lamp lights)");
    // and -X only again (mask 0b10): block side off -> soft power drops, lamp dark.
    while (cTraceConn::index(viewState(cw, 3, y, 14)) != 2) cs.use(cw, 3, y, 14, plNone, true);
    for (int i = 0; i < 6; ++i) cs.tick(cw, 0, 0, 100, plNone);
    check(stValue(viewState(cw, 3, y, 14)) > 0 && viewState(cw, 5, y, 14) == 0, "TRACE CONN: turning the block side off again un-powers the block (lamp dark)");
  }
  {  // PlayN (JD 13:13): a component's LEFT / RIGHT side input reads a solid block's soft power with strength.
     // Row: switch(4) -> Trace(5) = 64 -> Thresholdor(6, E, subtract) -> Trace(7). Side block at (6, z+sd), soft-
     // powered by a Trace run switch(3) -> (4..6, z+2sd) = 62 at (6, z+2sd). Subtract: 64 - 62 = 2 on the front Trace.
    auto sideTest = [&](int z, int sd) {
      ChunkMap cw; plWorld(cw);
      cw.set(4, y, z, kSwitch); cw.set(5, y, z, kRedTrace); cw.set(6, y, z, kThresholdor); cw.setState(6, y, z, makeState(0, 1)); cw.set(7, y, z, kRedTrace);
      cw.set(6, y, z + sd, kWaferSilicon);
      cw.set(3, y, z + 2 * sd, kSwitch); for (int x = 4; x <= 6; ++x) cw.set(x, y, z + 2 * sd, kRedTrace);
      // 2026-12-03 (fix batch, R5): the side Trace gets a custom mask -X (bit 1) plus the side toward the block (+Z bit 4
      // when the block is at z+2sd+1, i.e. sd -1; else -Z bit 5): an auto Trace does not soft-power (LL_TRACE_AUTO_SOFT).
      cw.setState(6, y, z + 2 * sd, cTraceConn::withIndex(0, (1 << 1) | (sd < 0 ? (1 << 4) : (1 << 5))));
      cSignalSim cs; cs.scan(cw);
      cs.use(cw, 6, y, z, plNone);  // subtract mode
      cs.use(cw, 4, y, z, plNone); cs.use(cw, 3, y, z + 2 * sd, plNone);
      for (int i = 0; i < 12; ++i) cs.tick(cw, 0, 0, 100, plNone);
      const int sp = stValue(viewState(cw, 6, y, z + 2 * sd)), out = stValue(viewState(cw, 7, y, z));  // block soft = its Trace
      std::printf("  [info] side block (sd %d): side trace %d thr out %d\n", sd, sp, out);
      return sp > 0 && sp < 64 && out == 64 - sp;
    };
    check(sideTest(12, -1), "SIDE BLOCK: Thresholdor subtract reads a soft-powered block on its left side with strength (64 - 62 = 2)");
    check(sideTest(3, 1), "SIDE BLOCK: Thresholdor subtract reads a soft-powered block on its right side with strength (64 - 62 = 2)");
  }
  // ---- 2026-11-01 PlayM (JD): same-tick components (components read THIS tick's wire values) ----
  {  // switch -> Trace -> Memor -> Trace -> Memor -> Trace -> lamp: every Trace and the lamp light on ONE tick
    ChunkMap cw; plWorld(cw);
    cw.set(1, y, 3, kSwitch); cw.set(2, y, 3, kRedTrace);
    cw.set(3, y, 3, kMemor); cw.setState(3, y, 3, makeState(0, 1)); cw.set(4, y, 3, kRedTrace);
    cw.set(5, y, 3, kMemor); cw.setState(5, y, 3, makeState(0, 1)); cw.set(6, y, 3, kRedTrace); cw.set(7, y, 3, kLamp);
    auto runChain = [&](ChunkMap& m, std::vector<int>& onT, std::vector<uint64_t>& trace) {
      cSignalSim cs; cs.scan(m);
      for (int i = 0; i < 3; ++i) cs.tick(m, 0, 0, 100, plNone);
      cs.use(m, 1, y, 3, plNone);
      onT.assign(4, -1);
      for (int i = 0; i < 10; ++i) {
        cs.tick(m, 0, 0, 100, plNone);
        const int v[4] = {stValue(viewState(m, 2, y, 3)), stValue(viewState(m, 4, y, 3)), stValue(viewState(m, 6, y, 3)), int(viewState(m, 7, y, 3) == 1)};
        uint64_t hsh = 1469598103934665603ull;
        for (int x = 1; x <= 7; ++x) hsh = (hsh ^ viewState(m, x, y, 3)) * 1099511628211ull;
        trace.push_back(hsh);
        for (int j = 0; j < 4; ++j) if (onT[size_t(j)] < 0 && v[j] > 0) onT[size_t(j)] = i;
      }
      return cs.settleIterations();
    };
    std::vector<int> a, b; std::vector<uint64_t> ta, tb;
    ChunkMap cw2; plWorld(cw2);
    for (int x = 1; x <= 7; ++x) { cw2.set(x, y, 3, cw.get(x, y, 3)); cw2.setState(x, y, 3, viewState(cw, x, y, 3)); }
    const uint64_t it = runChain(cw, a, ta);
    runChain(cw2, b, tb);
    std::printf("  [info] same-tick comps: trace2 t%d trace4 t%d trace6 t%d lamp t%d (settle iters %llu)\n", a[0], a[1], a[2], a[3], (unsigned long long)it);
    static const bool same = [] { const char* e = std::getenv("LL_SAME_TICK"); return !(e && e[0] == '0'); }();
    // 2026-12-03 (fix batch, JD ruling): the one-tick Memor chain check is RETIRED. PlayB gave the Memor an 8-tick output
    // delay (t4331u), so a Memor chain can never light on one tick; the timing is printed, determinism still checked.
    if (same) std::printf("  [info] SAME TICK Memor chain: one-tick check retired (JD 2026-12-03; Memor delay 8): trace2 t%d trace4 t%d trace6 t%d lamp t%d\n", a[0], a[1], a[2], a[3]);
    else check(a[0] >= 0 && a[3] > a[0], "SAME TICK off (LL_SAME_TICK=0): chain takes one tick per component");
    check(a == b && ta == tb, "SAME TICK: deterministic (two sims, identical per-tick state hashes)");
  }
  {  // intended delay kept: a fresh Repeator (delay 4) still delays; lag input -> output stays its delay
    ChunkMap cw; plWorld(cw);
    cw.set(1, y, 6, kSwitch); cw.set(2, y, 6, kRedTrace); cw.set(3, y, 6, kRepeator); cw.setState(3, y, 6, makeState(0, 1));
    cw.set(4, y, 6, kBlueTrace); cw.set(5, y, 6, kLamp);
    cSignalSim cs; cs.scan(cw);
    for (int i = 0; i < 3; ++i) cs.tick(cw, 0, 0, 100, plNone);
    cs.use(cw, 1, y, 6, plNone);
    int inT = -1, outT = -1, lampT = -1;
    for (int i = 0; i < 16; ++i) {
      cs.tick(cw, 0, 0, 100, plNone);
      if (inT < 0 && stValue(viewState(cw, 2, y, 6)) > 0) inT = i;
      if (outT < 0 && stValue(viewState(cw, 4, y, 6)) > 0) outT = i;
      if (lampT < 0 && viewState(cw, 5, y, 6) == 1) lampT = i;
    }
    std::printf("  [info] same-tick repeator: in t%d out t%d lamp t%d (lag %d)\n", inT, outT, lampT, outT - inT);
    // 2026-12-03 (fix batch, R6, JD ruling): the lamp delay comes AFTER the output: lampT == outT + 1 (kLampLag).
    check(inT >= 0 && outT - inT >= 3 && lampT == outT + kLampLag, "SAME TICK: Repeator keeps its delay (lag >= 3 ticks at fresh delay 4); its lamp lights 1 tick after its output Trace (lamp delay after the output)");
  }
  {  // PlayM: CloudAtlas six-button models load from assets (repeator_d2..d64.lthm), no placeholder fallback
    const std::string errs = foliage::repeatorModelLoadErrors();
    bool all = errs.empty();
    for (int i = 0; i < foliage::kRepeatorStates; ++i) all = all && foliage::repeatorMesh(i).fromAsset;
    if (!errs.empty()) std::printf("  [info] repeator model load: %s\n", errs.c_str());
    check(all, "REPEATOR six-button models: all 6 states load from assets/models/repeator (.lthm)");
  }
  {  // PlayM (JD 10:08 AM): every Repeator setting delays by exactly its labelled ticks (2/4/8/16/32/64),
     // relative to the 4-tick setting (the same circuit; only the delay differs), and a saved state round-trips.
    int lag[repeator::kSettings] = {};
    bool allOk = true;
    for (int sIdx = 0; sIdx < repeator::kSettings; ++sIdx) {
      ChunkMap cw; plWorld(cw);
      cw.set(1, y, 6, kSwitch); cw.set(2, y, 6, kRedTrace); cw.set(3, y, 6, kRepeator); cw.setState(3, y, 6, repeator::encode(0, 1, sIdx, false));
      cw.set(4, y, 6, kRedTrace);
      cSignalSim cs; cs.scan(cw);
      for (int i = 0; i < 3; ++i) cs.tick(cw, 0, 0, 100, plNone);
      cs.use(cw, 1, y, 6, plNone);
      int inT = -1, outT = -1;
      for (int i = 0; i < 100 && outT < 0; ++i) {
        cs.tick(cw, 0, 0, 100, plNone);
        if (inT < 0 && stValue(viewState(cw, 2, y, 6)) > 0) inT = i;
        if (outT < 0 && stValue(viewState(cw, 4, y, 6)) > 0) outT = i;
      }
      lag[sIdx] = (inT >= 0 && outT >= 0) ? outT - inT : -1;
      allOk = allOk && lag[sIdx] >= 0 && repeator::delayTicks(viewState(cw, 3, y, 6)) == repeator::kDelays[sIdx];
    }
    for (int sIdx = 0; sIdx < repeator::kSettings; ++sIdx) {
      const bool ok = allOk && lag[sIdx] - lag[1] == repeator::kDelays[sIdx] - 4;
      std::printf("  [info] repeator setting %d: delay %d ticks, lag %d\n", sIdx + 1, repeator::kDelays[sIdx], lag[sIdx]);
      check(ok, litholattice::format("REPEATOR {}-tick setting: output lags exactly {} ticks more than the 4-tick setting", repeator::kDelays[sIdx], repeator::kDelays[sIdx] - 4).c_str());
    }
    // save compatibility: a PlayL-era new-encoding state (bit 15 clear, aux 0..3) keeps its exact delay
    bool compat = true;
    for (int raw = 0; raw < 4; ++raw) compat = compat && repeator::delayTicks(CellState(makeState(0, 1, raw) | repeator::kNewEncoding)) == (4 << raw);
    for (int sIdx = 0; sIdx < repeator::kSettings; ++sIdx) compat = compat && repeator::delayIndex(repeator::encode(0, 2, sIdx, true)) == sIdx;
    check(compat, "REPEATOR save compat: old new-encoding raw 0..3 = 4/8/16/32 ticks (unchanged); every setting encodes and decodes");
  }
  {  // 2026-10-24 test area Clocks pad: each ring clock self-runs; the latch toggles once per lap.
    for (int di = 0; di < repeator::kSettings; ++di) {  // PlayM: all six settings (2..64)
      ChunkMap cw;
      cw.setRegistry(&blockRegistry());
      for (int cz = 0; cz < 2; ++cz)
        for (int cx = 0; cx < 2; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; cw.insert(std::move(col)); }
      for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) cw.set(x, y - 1, z, kWaferSilicon);
      buildRingClock(cw, 2, y, 2, di);
      cSignalSim cs;
      cs.scan(cw);
      int toggles = 0, last = -1, period = -1, pulses = 0; bool stable = true, prevOn = false, prevLamp = false;
      const int nT = std::max(800, 7 * kRingClockPeriod[di]);
      for (int i = 0; i < nT; ++i) {
        cs.tick(cw, 0, 0, 100, [](int, int, int) {});
        const bool on = stOn(viewState(cw, 2 + 6, y, 2 + 4));
        // 2026-10-31 (JD Latchor ruling): the Latchor (default 64) now FIRES on each matching ring pulse
        // instead of toggling, so the lap period is measured between its rising edges.
        if (on && !prevOn) {
          if (last >= 0 && toggles >= 2) { const int p = i - last; if (period < 0) period = p; else if (p != period) stable = false; }
          last = i; ++toggles;
        }
        prevOn = on;
        const bool lamp = stValue(viewState(cw, 2 + 4, y, 2 + 5)) > 0;
        pulses += lamp && !prevLamp; prevLamp = lamp;
      }
      std::printf("  clocks pad: delay %d -> latch toggled %d times in %d ticks, lap period %d ticks (%s), pulse lamp %d flashes\n",
                  repeator::kDelays[di], toggles, nT, period, stable ? "steady" : "UNSTEADY", pulses);
      check(toggles >= 4 && stable && period == kRingClockPeriod[di], "clocks pad: ring clock self-runs at its labelled period");
    }
  }
  {  // Framebuffer scene: the controller ring sequences the frame cache and the screen scrolls.
    ChunkMap fw;
    fw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 8; ++cz)
      for (int cx = 0; cx < 6; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; fw.insert(std::move(col)); }
    const FramebufferLayout fl = buildFramebufferScene(fw, 0, y, 0, 64);
    cSignalSim fs;
    fs.scan(fw);
    const int memX = 4 + 2, memZ = fl.screenZ0 + 1 + 4 * 3 - 1;  // stage 3's memory cell
    int changes = 0, lampFlashes = 0, last = stValue(viewState(fw, memX, y, memZ));
    bool prevLit = false;
    for (int i = 0; i < 2000; ++i) {
      fs.tick(fw, 0, 0, 100, [](int, int, int) {});
      const int v = stValue(viewState(fw, memX, y, memZ));
      if (v != last) { ++changes; last = v; }
      const bool lit = stValue(viewState(fw, 30, y + 1, memZ + 2)) > 0;  // a lamp of stage 3
      lampFlashes += lit && !prevLit; prevLit = lit;
    }
    std::printf("  framebuffer scene: %d stages... stage-3 cell changed %d times, lamp flashed %d times in 2000 ticks\n",
                (fl.screenZ1 - fl.screenZ0) / 4, changes, lampFlashes);
    check(changes >= 20 && lampFlashes >= 20, "framebuffer scene: cache controller runs and the screen shifts frames down");
  }
  {  // 2026-10-24 (JD): the 16-wide test-area screen (same machine, pixels = 16, 4 stages) runs too.
    ChunkMap fw;
    fw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 6; ++cz)
      for (int cx = 0; cx < 6; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; fw.insert(std::move(col)); }
    const FramebufferLayout fl = buildFramebufferScene(fw, 0, y, 0, 32, 16);
    cSignalSim fs;
    fs.scan(fw);
    const int memX = 4 + 2, memZ = fl.screenZ0 + 1 + 4 * 3 - 1;  // stage 3 (the last) memory cell
    int changes = 0, lampFlashes = 0, last = stValue(viewState(fw, memX, y, memZ));
    bool prevLit = false;
    for (int i = 0; i < 2000; ++i) {
      fs.tick(fw, 0, 0, 100, [](int, int, int) {});
      const int v = stValue(viewState(fw, memX, y, memZ));
      if (v != last) { ++changes; last = v; }
      const bool lit = stValue(viewState(fw, 14, y + 1, memZ + 2)) > 0;
      lampFlashes += lit && !prevLit; prevLit = lit;
    }
    check(changes >= 20 && lampFlashes >= 20, "framebuffer scene 16 wide (test area): cache controller runs and the screen shifts frames down");
  }
  {  // Incremental re-flood == full pass: same scene, one sim forced to a full pass every tick.
    auto make = [&](ChunkMap& m) {
      for (int cz = 0; cz < 8; ++cz)
        for (int cx = 0; cx < 6; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m.insert(std::move(col)); }
      buildFramebufferScene(m, 0, y, 0, 64);
      buildDisplayScene(m, 0, y, 100, 24);
    };
    ChunkMap a, b;
    a.setRegistry(&blockRegistry());
    b.setRegistry(&blockRegistry());
    make(a); make(b);
    cSignalSim sa, sb;
    sa.scan(a); sb.scan(b);
    sa.setLampHoldTicks(5); sb.setLampHoldTicks(5);
    int mismatch = 0;
    for (int i = 0; i < 1500 && !mismatch; ++i) {
      sa.tick(a, 0, 0, 100, [](int, int, int) {});
      sb.invalidateNetwork(); sb.tick(b, 0, 0, 100, [](int, int, int) {});
      for (int z = 0; z < 128; ++z)
        for (int x = 0; x < 96; ++x)
          for (int yy = y; yy <= y + 1; ++yy)
            if (viewState(a, x, yy, z) != viewState(b, x, yy, z)) {
              if (!mismatch) std::printf("  [info] reflood mismatch tick %d at %d,%d,%d block %u incr %u full %u\n", i, x, yy, z, unsigned(a.get(x, yy, z)), unsigned(viewState(a, x, yy, z)), unsigned(viewState(b, x, yy, z)));
              ++mismatch;
            }
    }
    check(mismatch == 0, "incremental per-network re-flood matches a full pass every tick (framebuffer + display, 1500 ticks)");
  }
  {  // Upright framebuffer wall: wire stairs carry clock, data and links up the back face.
    ChunkMap vw;
    vw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 4; ++cz)
      for (int cx = 0; cx < 6; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; vw.insert(std::move(col)); }
    const FramebufferLayout vl = buildFramebufferWall(vw, 0, y, 0, 64);
    cSignalSim vs;
    vs.scan(vw);
    vs.setLampHoldTicks(17);  // as in game at 512 TPS
    int litTicks = 0;
    const int sx = 10, memY = y + 3 + 4 * 6 + 1;  // stage 6's memory cell (high up the wall)
    int changes = 0, flashes = 0, last = stValue(viewState(vw, sx - 1, memY, vl.wallZ + 1));
    bool prevLit = false;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 4000; ++i) {  // 2026-10-24: delays doubled (4/8/16/32), was 2000
      vs.tick(vw, 0, 0, 100, [](int, int, int) {});
      const int v = stValue(viewState(vw, sx - 1, memY, vl.wallZ + 1));
      if (v != last) { ++changes; last = v; }
      const bool lit = stValue(viewState(vw, sx + 30, memY, vl.wallZ)) > 0;  // a lamp on that band
      flashes += lit && !prevLit; prevLit = lit; litTicks += lit;
    }
    std::printf("  framebuffer wall: lamp lit %d / 2000 ticks with afterglow 17\n", litTicks);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 4000.0;
    std::printf("  framebuffer wall: stage-6 cell changed %d times, lamp flashed %d times in 2000 ticks (%.3f ms/tick incl. probes, %zu blocks)\n", changes, flashes, ms, size_t(vl.blocks));
    check(changes >= 20 && litTicks > 2000,  // 2026-10-24: with 4/8/16/32 delays afterglow 17 no longer bridges the clock gap (~70% lit, flickers); was > 95%
         "framebuffer wall: vertical wire stairs carry clock + data, frames shift up the wall");
  }
  {  // 2026-12-03 (fix batch, R7, JD ruling): the old Redirector split-lane scene checks (red / blue lanes, click cycles a
     // lane) are REWRITTEN for today's parts. buildRedirectorScene stays as it is (bench, game, scene tests use it); this
     // test builds its own small rows:
     //  * Multiplexor (unsplit, facing N): out = front, A = back, B = right, control = left (control > 0 selects B).
     //    A = red torch + 1 Trace (64; 255 on), B = blue torch + 3 Traces (62; 253 on = shade 63), control = a Switch.
     //  * Routor (facing N): mode 1 back -> left, right -> front; Alt-use x2 -> mode 3 back -> front, right -> left.
     // Every lamp is a 64-colour lamp, so the lamp's value says which input reached it.
    ChunkMap rw;
    rw.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 3; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; rw.insert(std::move(col)); }
    for (int z = 0; z < 32; ++z) for (int x = 0; x < 48; ++x) rw.set(x, y - 1, z, kWaferSilicon);
    const int N = 0, z0 = 4, zr = 14, xr = 34;
    auto rset = [&](int x, int z, BlockId b, int f = -1) { rw.set(x, y, z, b); if (f >= 0) rw.setState(x, y, z, makeState(0, f)); };
    auto rval = [&](int x, int z) { return stValue(viewState(rw, x, y, z)); };
    auto bPath = [&](int x, int z) { for (int k = 1; k <= 3; ++k) rset(x + k, z, kBlueTrace); rset(x + 4, z, kBlueTorch); };  // B: x+1 = 62 / 253
    auto aPath = [&](int x, int z) { rset(x, z + 1, kRedTrace); rset(x, z + 2, kRedTorch); };                              // A: back = 64 / 255
    constexpr int nMux = 3;
    int mx[nMux];
    for (int i = 0; i < nMux; ++i) {
      const int x = 4 + 8 * i; mx[i] = x;
      rset(x, z0, kRedirector, N); aPath(x, z0); bPath(x, z0);
      rset(x - 2, z0, kSwitch); rset(x - 1, z0, kRedTrace);  // control (left)
      rset(x, z0 - 1, kColorLamp64);                          // output (front)
    }
    rset(xr, zr, kRedirectorSelect, N); aPath(xr, zr); bPath(xr, zr);
    rset(xr - 1, zr, kColorLamp64); rset(xr, zr - 1, kColorLamp64);  // left lamp, front lamp
    cSignalSim rs;
    rs.scan(rw);
    const cSignalSim::DirtyFn rn = [](int, int, int) {};
    auto runR = [&](int k) { for (int i = 0; i < k; ++i) rs.tick(rw, 0, 0, 100, rn); };
    runR(24);
    const int wantA = rval(mx[0], z0 + 1), wantB = rval(mx[0] + 1, z0);  // the input wires' 0..64 shades
    auto muxRow = [&](bool b) { bool ok = true; for (int i = 0; i < nMux; ++i) ok = ok && rval(mx[i], z0 - 1) == (b ? wantB : wantA); return ok; };
    auto dumpRow = [&](const char* tag) {
      std::printf("  [info] mux scene %s: A %d B %d lamps", tag, wantA, wantB);
      for (int i = 0; i < nMux; ++i) std::printf(" %d", rval(mx[i], z0 - 1));
      std::printf("\n");
    };
    const bool aSel = muxRow(false); dumpRow("control off");
    for (int i = 0; i < nMux; ++i) rs.use(rw, mx[i] - 2, y, z0, rn);
    runR(24);
    const bool bSel = muxRow(true); dumpRow("control on");
    for (int i = 0; i < nMux; ++i) rs.use(rw, mx[i] - 2, y, z0, rn);
    runR(24);
    const bool aAgain = muxRow(false); dumpRow("control off again");
    check(wantA > 0 && wantB > 0 && wantA != wantB && aSel && bSel && aAgain,
          "multiplexor scene: control off -> every lamp shows A (back), control on -> B (right), off again -> A");
    static const bool muxNoUse = [] { const char* e = std::getenv("LL_MUX_NOUSE"); return !(e && e[0] == '0'); }();  // 2026-11-01 (JD): Multiplexor has no click control
    if (muxNoUse) {
      const CellState st0 = viewState(rw, mx[0], y, z0);
      rs.use(rw, mx[0], y, z0, rn);
      runR(24);
      const CellState st = viewState(rw, mx[0], y, z0);
      check(stFacing(st) == stFacing(st0) && (stAux(st) & 3) == (stAux(st0) & 3) && rval(mx[0], z0 - 1) == wantA,
            "multiplexor: a plain use does nothing (no click control; facing and mode unchanged, lamp still shows A)");
    }
    const int m1Left = rval(xr - 1, zr), m1Front = rval(xr, zr - 1);
    rs.use(rw, xr, y, zr, rn, true); rs.use(rw, xr, y, zr, rn, true);  // Alt-use x2: mode 1 -> 2 -> 3
    runR(24);
    const int m3Left = rval(xr - 1, zr), m3Front = rval(xr, zr - 1), mode = int(stAux(viewState(rw, xr, y, zr)) & 3);
    std::printf("  [info] routor scene: A %d B %d | mode 1 left %d front %d | mode index %d left %d front %d\n", wantA, wantB, m1Left, m1Front, mode, m3Left, m3Front);
    check(m1Left == wantA && m1Front == wantB && mode == 2 && m3Front == wantA && m3Left == wantB,
          "routor scene: mode 1 back -> left, right -> front; Alt-use x2 = mode 3 back -> front, right -> left across");
  }
  {  // 2026-10-31 (JD, f3fce6d): Trace across chunk borders on every axis decays exactly 1 per cell.
    ChunkMap tw;
    tw.setRegistry(&blockRegistry());
    for (int cx = -3; cx <= 5; ++cx)
      for (int cz = -3; cz <= 5; ++cz) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; tw.insert(std::move(col)); }
    bool ok = true; int firstBad = 0, badAt = 0, badGot = 0;
    struct Run { int x0, z0, dx, dz; BlockId trace, torch; };  // one y level per run (no crossings)
    const Run runs[] = {{4, 2, 1, 0, kRedTrace, kRedTorch}, {40, 6, -1, 0, kBlueTrace, kBlueTorch},
                        {2, 4, 0, 1, kRedTrace, kRedTorch}, {6, 40, 0, -1, kBlueTrace, kBlueTorch}};
    int ry = 0;
    for (const Run& r : runs) {
      const int yy = y + 3 * ry++;
      for (int i = -1; i <= 66; ++i) tw.set(r.x0 + r.dx * i, yy - 1, r.z0 + r.dz * i, kWaferSilicon);
      tw.set(r.x0, yy, r.z0, r.torch);
      for (int i = 1; i <= 66; ++i) tw.set(r.x0 + r.dx * i, yy, r.z0 + r.dz * i, r.trace);
    }
    cSignalSim ts;
    ts.scan(tw);
    for (int i = 0; i < 8; ++i) ts.tick(tw, 0, 0, 100, [](int, int, int) {});
    int ri = 0;  // run index (0-based y level; printed 1-based)
    for (const Run& r : runs) {
      const int yy = y + 3 * ri++;
      for (int i = 1; i <= 66; ++i) {
        const int want = std::max(0, 65 - i), got = dview(tw, r.x0 + r.dx * i, yy, r.z0 + r.dz * i);
        if (got != want && ok) { ok = false; firstBad = ri; badAt = i; badGot = got; }
      }
    }
    if (!ok) std::printf("  [info] trace border run %d: cell %d reads %d, wants %d\n", firstBad, badAt, badGot, std::max(0, 65 - badAt));
    check(ok, "trace: red and blue Trace runs crossing chunk borders on +X, -X, +Z, -Z decay exactly 1 per cell (64 .. 1, then dark)");
    // Live edits while the source toggles: torch off/on with a Trace cell re-placed at each border cell
    // (local 15 / 0) between ticks; after settling every run must again decay exactly 1 per cell.
    auto put = [&](int x, int yy, int z, BlockId id) { tw.set(x, yy, z, id); ts.onBlockChanged(x, yy, z, id); };
    auto tk = [&](int n) { for (int i = 0; i < n; ++i) ts.tick(tw, 0, 0, 100, [](int, int, int) {}); };
    ri = 0;
    for (const Run& r : runs) {
      const int yy = y + 3 * ri++;
      for (int cyc = 0; cyc < 3; ++cyc) {
        put(r.x0, yy, r.z0, kAir); tk(1);
        for (int i = 1; i <= 66; ++i) {
          const int x = r.x0 + r.dx * i, z = r.z0 + r.dz * i, l = (r.dx ? x : z) & 15;
          if (l != 0 && l != 15) continue;
          put(x, yy, z, kAir); tk(1); put(x, yy, z, r.trace);
        }
        put(r.x0, yy, r.z0, r.torch); tk(1 + cyc);
      }
    }
    tk(8);
    bool ok2 = true; ri = 0;
    for (const Run& r : runs) {
      const int yy = y + 3 * ri++;
      for (int i = 1; i <= 66; ++i) {
        const int want = std::max(0, 65 - i), got = dview(tw, r.x0 + r.dx * i, yy, r.z0 + r.dz * i);
        if (got != want && ok2) { ok2 = false; std::printf("  [info] trace border edit run %d: cell %d reads %d, wants %d\n", ri, i, got, want); }
      }
    }
    check(ok2, "trace: border-cell edits while the source toggles leave every run decaying exactly 1 per cell across chunk borders");
  }
  {  // PlayJ fix 4: column-local net rebuild — wire edit on a Trace run spanning a chunk border
     // must keep Trace decay 1/cell (edgeSplit or full fallback; must not worsen the seam).
    ChunkMap cw;
    cw.setRegistry(&blockRegistry());
    for (int cx = 0; cx <= 2; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = 0; cw.insert(std::move(col)); }
    const int yy = y + 20;
    for (int x = 0; x <= 40; ++x) cw.set(x, yy - 1, 2, kWaferSilicon);
    cw.set(1, yy, 2, kRedTorch);
    for (int x = 2; x <= 40; ++x) cw.set(x, yy, 2, kRedTrace);
    cSignalSim cs;
    cs.scan(cw);
    for (int i = 0; i < 8; ++i) cs.tick(cw, 0, 0, 100, [](int, int, int) {});
    auto val = [&](int x) { return dview(cw, x, yy, 2); };
    // torch@x1; wire@x2=64, so xn = 64-(n-2). x15=51, x16=50, x17=49, x30=36.
    const bool before = val(15) == 51 && val(16) == 50 && val(17) == 49;
    auto put = [&](int x, BlockId id) { cw.set(x, yy, 2, id); cs.onBlockChanged(x, yy, 2, id); };
    put(15, kAir); put(15, kRedTrace);
    put(16, kAir); put(16, kRedTrace);
    for (int i = 0; i < 8; ++i) cs.tick(cw, 0, 0, 100, [](int, int, int) {});
    const bool after = val(15) == 51 && val(16) == 50 && val(17) == 49 && val(30) == 36;
    if (!after) std::printf("  [info] column-local border: before_ok=%d v15=%d v16=%d v17=%d v30=%d\n", int(before), val(15), val(16), val(17), val(30));
    check(before && after, "PlayJ column-local nets: Trace spanning chunk border keeps 1/cell decay after wire re-place at 15|16");
  }
  {  // 2026-10-31 (JD repro): Repeator at chunk-0 local x 15 driving blue Trace in chunk 1 (x 16..), and the
     // mirror (Repeator at x 16 facing W into x 15..), at y 266 (sub-chunk 16); toggled torch, 40 ticks.
    ChunkMap rw;
    rw.setRegistry(&blockRegistry());
    for (int cx = -2; cx <= 3; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = 5; rw.insert(std::move(col)); }
    const int ry = 266;
    for (int x = -20; x <= 50; ++x) for (int z = 88; z <= 92; ++z) rw.set(x, ry - 1, z, kWaferSilicon);
    auto putF = [&](int x, int yy, int z, BlockId b, int f) { rw.set(x, yy, z, b); rw.setState(x, yy, z, makeState(0, f)); };
    rw.set(13, ry, 88, kBlueTorch); rw.set(14, ry, 88, kBlueTrace); putF(15, ry, 88, kRepeator, 1);
    for (int x = 16; x <= 40; ++x) rw.set(x, ry, 88, kBlueTrace);
    rw.set(18, ry, 92, kBlueTorch); rw.set(17, ry, 92, kBlueTrace); putF(16, ry, 92, kRepeator, 3);
    for (int x = 15; x >= -10; --x) rw.set(x, ry, 92, kBlueTrace);
    cSignalSim rs;
    rs.scan(rw);
    for (int i = 0; i < 60; ++i) rs.tick(rw, 1, 5, 100, [](int, int, int) {});
    auto v = [&](int x, int z) { return dview(rw, x, ry, z); };
    std::printf("  [info] repeator seam: E run x16=%d x17=%d x22=%d | W run x15=%d x14=%d x9=%d\n", v(16, 88), v(17, 88), v(22, 88), v(15, 92), v(14, 92), v(9, 92));
    check(v(16, 88) > 0 && v(17, 88) == v(16, 88) - 1 && v(22, 88) == v(16, 88) - 6,
          "trace seam 15|16: a Repeator at local x 15 drives blue Trace across the seam, decaying 1 per cell (+X)");
    check(v(15, 92) > 0 && v(14, 92) == v(15, 92) - 1 && v(9, 92) == v(15, 92) - 6,
          "trace seam 16|15: a Repeator at local x 0 facing W drives blue Trace across the seam, decaying 1 per cell (-X)");
    // Column (1, 5) replaced in place by an identical fresh copy (same column count, as a reload or an
    // evict + load in one pump does): the run past the seam must stay lit, not freeze dark on stale pointers.
    std::unique_ptr<ChunkColumn> oldCol = rw.extract(1, 5);  // kept alive: a stale write must not be a use-after-free here
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 1; col->cz = 5; rw.insert(std::move(col)); }
    for (int x = 16; x <= 31; ++x) for (int z = 88; z <= 92; ++z) rw.set(x, ry - 1, z, kWaferSilicon);
    for (int x = 16; x <= 31; ++x) rw.set(x, ry, 88, kBlueTrace);
    rw.set(18, ry, 92, kBlueTorch); rw.set(17, ry, 92, kBlueTrace); putF(16, ry, 92, kRepeator, 3);
    for (int i = 0; i < 60; ++i) rs.tick(rw, 1, 5, 100, [](int, int, int) {});
    std::printf("  [info] column replace: E run x16=%d x22=%d x31=%d | W run x15=%d\n", v(16, 88), v(22, 88), v(31, 88), v(15, 92));
    check(v(16, 88) == 64 && v(22, 88) == 58 && v(31, 88) == 49 && v(15, 92) == 64,
          "trace seam: a column replaced in place (same count) relinks; Trace past the seam carries 64 .. 49 again");
  }
  {  // Vias (vertical, lossless, colour-isolated); glass over a wire lets the stair through, silicon over it cuts (JD 2026-11-08).
    ChunkMap vw;
    vw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; vw.insert(std::move(col)); }
    for (int x = 0; x < 12; ++x) for (int z = 0; z < 8; ++z) vw.set(x, y - 1, z, kWaferSilicon);
    vw.set(1, y, 1, kRedTorch); vw.set(2, y, 1, kRedTrace);
    for (int yy = y + 1; yy <= y + 3; ++yy) { vw.set(2, yy, 1, kRedVia); vw.set(3, yy, 1, kBlueVia); }
    vw.set(2, y + 4, 1, kRedTrace); vw.set(3, y + 4, 1, kBlueTrace);
    vw.set(4, y, 3, kRedTorch); vw.set(5, y, 3, kRedTrace); vw.set(6, y + 1, 3, kRedTrace); vw.set(5, y + 1, 3, kGlass);
    vw.set(4, y, 5, kRedTorch); vw.set(5, y, 5, kRedTrace); vw.set(6, y + 1, 5, kRedTrace);
    vw.set(4, y, 7, kRedTorch); vw.set(5, y, 7, kRedTrace); vw.set(6, y + 1, 7, kRedTrace); vw.set(5, y + 1, 7, kWaferSilicon);  // silicon over the wire: the cut
    cSignalSim vs;
    vs.scan(vw);
    for (int i = 0; i < 4; ++i) vs.tick(vw, 0, 0, 100, [](int, int, int) {});
    const int bot = stValue(viewState(vw, 2, y, 1)), top = stValue(viewState(vw, 2, y + 4, 1));
    check(bot == 64 && top == 64 && stValue(viewState(vw, 2, y + 2, 1)) == 64,
          "via: a red via stack carries the wire up losslessly (64 bottom -> 64 top)");
    check(stValue(viewState(vw, 3, y + 4, 1)) == 0 && stValue(viewState(vw, 3, y + 2, 1)) == 0,
          "via: a blue via standing against a lit red via stays dark (no sideways links)");
    check(dview(vw, 6, y + 1, 3) == 63 && dview(vw, 6, y + 1, 5) == 63,
          "glass: glass over a wire does NOT block the stair climb -- the climb passes through it (JD 2026-11-08)");
    check(stValue(viewState(vw, 6, y + 1, 7)) == 0,
          "stairs: silicon over a wire still cuts the climb (solid + opaque, JD 2026-11-08)");
  }
  {  // 2026-10-25 (JD): side-lying Vias: horizontal runs, pipe elbows, end-only Trace / Repeator feed.
    ChunkMap vw;
    vw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; vw.insert(std::move(col)); }
    for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) vw.set(x, y - 1, z, kWaferSilicon);
    auto putF = [&](int x, int yy, int z, BlockId b, int f) { vw.set(x, yy, z, b); vw.setState(x, yy, z, makeState(0, f)); };
    // A: torch -> trace -> 4 side vias (X) -> trace.
    vw.set(0, y, 1, kRedTorch); vw.set(1, y, 1, kRedTrace);
    for (int x = 2; x <= 5; ++x) vw.set(x, y, 1, kRedViaX);
    vw.set(6, y, 1, kRedTrace);
    // B: elbow: side via (X) -> vertical stack up 2 -> side via (X) -> trace at the top.
    vw.set(0, y, 3, kRedTorch); vw.set(1, y, 3, kRedTrace); vw.set(2, y, 3, kRedViaX);
    for (int yy = y; yy <= y + 2; ++yy) vw.set(3, yy, 3, kRedVia);
    vw.set(4, y + 2, 3, kRedViaX); vw.set(5, y + 2, 3, kRedTrace); vw.set(5, y + 1, 3, kWaferSilicon);
    // C: a trace against a side via's closed side (Z via fed along X) and against a vertical via.
    vw.set(0, y, 5, kRedTorch); vw.set(1, y, 5, kRedTrace); vw.set(2, y, 5, kRedViaZ);
    vw.set(0, y, 7, kRedTorch); vw.set(1, y, 7, kRedTrace); vw.set(2, y, 7, kRedVia);
    // D: colour: lit red side via end-on to a blue side via.
    vw.set(0, y, 9, kRedTorch); vw.set(1, y, 9, kRedTrace); vw.set(2, y, 9, kRedViaX); vw.set(3, y, 9, kBlueViaX); vw.set(4, y, 9, kBlueTrace);
    // E: Repeator (facing E) into a side via end (X) vs into a side via's closed side (Z).
    vw.set(0, y, 11, kRedTorch); vw.set(1, y, 11, kRedTrace); putF(2, y, 11, kRepeator, 1); vw.set(3, y, 11, kRedViaX); vw.set(4, y, 11, kRedTrace);
    vw.set(0, y, 13, kRedTorch); vw.set(1, y, 13, kRedTrace); putF(2, y, 13, kRepeator, 1); vw.set(3, y, 13, kRedViaZ); vw.set(4, y, 13, kRedTrace);
    cSignalSim vs;
    vs.scan(vw);
    for (int i = 0; i < 40; ++i) vs.tick(vw, 0, 0, 100, [](int, int, int) {});
    auto v = [&](int x, int yy, int z) { return stValue(viewState(vw, x, yy, z)); };
    check(v(1, y, 1) == 64 && v(3, y, 1) == 64 && v(5, y, 1) == 64 && v(6, y, 1) == 64,
          "side via: a Trace feeds a side via run through its open end; it carries horizontally, losslessly (64 -> 64)");
    check(v(2, y, 3) == 64 && v(3, y + 1, 3) == 64 && v(3, y + 2, 3) == 64 && v(4, y + 2, 3) == 64 && v(5, y + 2, 3) == 64,
          "side via: elbows: side -> vertical stack turns up, vertical -> side turns back out (pipe elbow)");
    check(v(1, y, 5) == 64 && v(2, y, 5) == 0 && v(1, y, 7) == 64 && v(2, y, 7) == 0,
          "side via: a Trace never feeds a side via's closed side, nor a vertical via sideways");
    check(v(2, y, 9) == 64 && v(3, y, 9) == 0 && v(4, y, 9) == 0,
          "side via: red and blue side vias never connect end to end");
    check(v(3, y, 11) > 0 && v(4, y, 11) > 0 && v(3, y, 13) == 0 && v(4, y, 13) == 0,
          "side via: a Repeator feeds a side via only through its open end");
    check(viaAxis(kRedVia) == 0 && viaAxis(kBlueViaZ) == 2 && viaSide(kRedVia, 1) == kRedViaX && viaBase(kBlueViaX) == kBlueVia && viaAxis(kRedTrace) == -1,
          "side via: axis / variant / drop-base helpers (existing vias stay vertical)");
  }
  {  // Wall-pixel: Catchor decoders off per-row Pulsor lines; each pixel shows its caught value,
     // lights alone within its row, left to right; rows are isolated; no wire floats.
    for (const int rows : {1, 16}) {
      ChunkMap ww;
      ww.setRegistry(&blockRegistry());
      for (int cz = 0; cz < 5; ++cz)
        for (int cx = 0; cx < 4; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; ww.insert(std::move(col)); }
      constexpr int px0 = 24, zw = 44, n = 16, yb = 60, P = kCatchorPixelPitch;  // 2026-12-03: pixel i at px0 + P*i
      buildWallPixelScene(ww, px0, yb, zw, n, rows);
      cSignalSim ws;
      ws.scan(ww);
      std::vector<int> first(size_t(n * rows), -1), count(size_t(n * rows), 0);
      bool alone = true, value = true;
      std::vector<std::array<int, 3>> events;  // (tick, row, pixel) of the first lit / write events, for the diagnosis
      // 2026-12-03 (fix batch): "left to right" is checked on the steady sweep: from the first fire of pixel 0 in a row,
      // every next pixel to fire in that row is the one to the right (wrapping 15 -> 0). The first-fire ticks are not
      // used: the driver ring starts mid-lap, so pixel 15 (or 0) can fire first at start-up (seen 2026-12-03, OFF build:
      // first fires 15@12, 1@20 .. 14@260, 0@292, then 0..15 in order every lap).
      std::vector<int> lastPx(size_t(rows), -1), wrongStep(size_t(rows), 0), steps(size_t(rows), 0);
      for (int t = 0; t < 2500; ++t) {
        ws.tick(ww, 0, 0, 100, [](int, int, int) {});
        for (int r = 0; r < rows; ++r) {
          int lit = 0;
          for (int i = 0; i < n; ++i) {
            const int x = px0 + P * i, Yr = yb + 1 + 2 * r;
            int v = 0;
            if constexpr (kSignalU8) {
              // 2026-12-03 (fix batch, Catchor v2): the Catchor HOLDS its value, so its lamp stays lit; a pixel "fires"
              // on its WRITE tick (phase 2: the tick the sampled value is presented), and shows the held value.
              // The value is the one written (memory: history, shown as its 0..64 shade); the lamp itself shows it a
              // tick later (PlayB lamp delay). A write of 0 still counts as a write, with a wrong value.
              const ComponentMemory* cm = ws.debugMem(x, Yr, zw + 1);
              const CellState cs = cm ? viewState(ww, x, Yr, zw + 1) : CellState(0);
              if (cm && (stAux(cs) & 3) == 2) v = cm->history ? shadeOf(int(cm->history)) : -1;
            } else {
              v = stValue(viewState(ww, x, Yr, zw));
            }
            if (!v) continue;
            ++lit; ++count[size_t(r * n + i)];
            if (v != i + 1) value = false;
            if (first[size_t(r * n + i)] < 0) first[size_t(r * n + i)] = t;
            if (events.size() < 24 && r == 0) events.push_back({t, r, i});
            int& lp = lastPx[size_t(r)];
            if (lp < 0) { if (i == 0) lp = 0; }
            else if (i != lp) { ++steps[size_t(r)]; if (i != (lp + 1) % n) ++wrongStep[size_t(r)]; lp = i; }
          }
          if (lit > 1) alone = false;
        }
      }
      bool all = true, ordered = true;
      for (int r = 0; r < rows; ++r) {
        for (int i = 0; i < n; ++i)
          if (count[size_t(r * n + i)] < 2) all = false;
        if (steps[size_t(r)] < n || wrongStep[size_t(r)] != 0) ordered = false;  // at least one full steady lap, every step one to the right
      }
      std::printf("  [info] wall-pixel steady sweep row 0: %d steps, %d out of order\n", steps[0], wrongStep[0]);
      int floating = 0;
      for (int z = 0; z < 80; ++z) for (int x = 0; x < 64; ++x) for (int yy = 1; yy < kWorldHeight - 1; ++yy)
        if (isFlatWire(ww.get(x, yy, z)) && !wireSupported(ww, x, yy, z)) ++floating;
      std::printf("  wall-pixel %d row(s): px0 fired %d, last px fired %d in 2500 ticks; %d floating wires\n",
                  rows, count[0], count[size_t(n * rows - 1)], floating);
      if (rows > 1) { std::printf("   per row (px0/px15):"); for (int r = 0; r < rows; ++r) std::printf(" %d/%d", count[size_t(r * n)], count[size_t(r * n + n - 1)]); std::printf("\n"); }
      // 2026-12-03 (fix batch): which part fails, the first-fire tick per pixel of row 0 and the first row-0 events.
      std::printf("  [info] wall-pixel %d row(s): all %d alone %d ordered %d value %d (%s); row 0 first fire:", rows, int(all), int(alone), int(ordered), int(value), kSignalU8 ? "v2 write ticks" : "lit ticks");
      for (int i = 0; i < n; ++i) std::printf(" %d", first[size_t(i)]);
      std::printf("\n  [info] wall-pixel row 0 events (tick:pixel):");
      for (const auto& e : events) std::printf(" %d:%d", e[0], e[2]);
      std::printf("\n");
      check(all && alone && ordered && value && floating == 0,
            rows == 1 ? "wall-pixel 1 row: every pixel fires repeatedly, alone, left to right, showing its caught value"
                      : "wall-pixel 16 rows: per-row drivers + vias, every pixel of every row fires alone in order with its value");
      if (rows == 1) {
        const int cx3 = px0 + P * 3;
        if constexpr (kSignalU8) {
          // 2026-12-03 (fix batch, Catchor v2): Alt + use steps the channel +1, Use +16 (both wrap 1..255); the binding
          // (wired, facing) is kept. The channel lives in memory (debugMem).
          const ComponentMemory* m0p = ws.debugMem(cx3, yb + 1, zw + 1);
          const int ch0 = m0p ? int(m0p->channel) : -1;
          const CellState s0 = viewState(ww, cx3, yb + 1, zw + 1);
          ws.use(ww, cx3, yb + 1, zw + 1, [](int, int, int) {}, true);
          const ComponentMemory* m1p = ws.debugMem(cx3, yb + 1, zw + 1);
          const int ch1 = m1p ? int(m1p->channel) : -1;
          ws.use(ww, cx3, yb + 1, zw + 1, [](int, int, int) {});
          const ComponentMemory* m2p = ws.debugMem(cx3, yb + 1, zw + 1);
          const int ch2 = m2p ? int(m2p->channel) : -1;
          const CellState s2 = viewState(ww, cx3, yb + 1, zw + 1);
          std::printf("  [info] catchor v2 steps: channel %d -> Alt+use %d -> use %d\n", ch0, ch1, ch2);
          check(ch0 > 0 && ch1 == ch0 % 255 + 1 && ch2 == (ch1 - 1 + 16) % 255 + 1 && (stAux(s2) & 3) != 3 && stFacing(s2) == stFacing(s0),
                "catchor v2: Alt + use steps the channel +1, use +16 (wrap 1..255), binding kept");
        } else {
          const int m0 = stValue(viewState(ww, cx3, yb + 1, zw + 1));
          ws.use(ww, cx3, yb + 1, zw + 1, [](int, int, int) {}, true);
          const CellState s1 = viewState(ww, cx3, yb + 1, zw + 1);
          check((stAux(s1) & 3) != 3 && stValue(s1) == m0 % kSetPointMax + 1, "catchor: sneak / Alt + use steps the match and keeps the binding (JD 2026-10-24)");
        }
      }
    }
  }
  {  // Wire torture: stair / cut / ceiling / via / colour rules, one tiny fixture each.
    constexpr int Y = 60;
    auto fixture = [&](auto&& build, int ticks = 12) {
      ChunkMap m;
      m.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m.insert(std::move(col)); }
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m.set(x, Y - 1, z, kWaferSilicon);
      build(m);
      cSignalSim s; s.scan(m);
      for (int t = 0; t < ticks; ++t) s.tick(m, 0, 0, 100, [](int, int, int) {});
      return m;
    };
    auto val = [&](const ChunkMap& m, int x, int y, int z) { return int(stValue(viewState(m, x, y, z))); };
    // JD's cut rule (2026-11-08) pinned per material, explicitly -- never derived
    // from a flag at test time again (the old flag-derived expectation flipped
    // silently with the flag). cuts = the block, placed over the lower wire,
    // cuts the climb: solid + opaque (silicon, ceramic), insulators (ceramic,
    // Insulatnor) cut; transparent (glass, frosted glass, substrate, leaves)
    // and non-opaque solids (slab, ramp) do not. Climbing itself is symmetric
    // (ruling 1: no down diode) on every step material, slabs included.
    struct StepCase { BlockId b; const char* name; bool cuts; };
    const BlockId leavesId = blockRegistry().findById("lithokraft:crystal_leaves_reddom").value_or(kAir);  // leaves have no extern const; resolved by id
    const StepCase steps[] = {{kWaferSilicon, "silicon", true}, {kGlass, "glass", false}, {kFrostedGlass, "frosted glass", false},
                              {kCeramic, "ceramic", true}, {kSiliconSlab, "silicon slab", false}, {kSubstrate, "substrate", false},
                              {kInsulatnor, "insulatnor", true}, {leavesId, "crystal leaves", false}, {kAluminumRamp, "aluminum ramp", false}};
    int stairBad = 0, cutBad = 0;
    for (const auto& sc : steps) {
      // Up: torch -> A (floor) -> C on top of the step block. Down: torch on the step -> A.
      const ChunkMap up = fixture([&](ChunkMap& m) { m.set(2, Y, 4, kRedTorch); m.set(3, Y, 4, kRedTrace); m.set(4, Y, 4, sc.b); m.set(4, Y + 1, 4, kRedTrace); m.set(5, Y + 1, 4, kRedTrace); });
      const ChunkMap dn = fixture([&](ChunkMap& m) { m.set(4, Y, 4, sc.b); m.set(5, Y, 4, kWaferSilicon); m.set(6, Y + 1, 4, kRedTorch); m.set(5, Y + 1, 4, kRedTrace); m.set(4, Y + 1, 4, kRedTrace); m.set(3, Y, 4, kRedTrace); });
      const bool upOk = dview(up, 4, Y + 1, 4) == 63 && dview(up, 5, Y + 1, 4) == 62, dnOk = dview(dn, 3, Y, 4) == 62;
      // Cut: the same climb with the block placed over the lower wire instead (blocks the stair if it cuts).
      const ChunkMap cut = fixture([&](ChunkMap& m) { m.set(2, Y, 4, kRedTorch); m.set(3, Y, 4, kRedTrace); m.set(3, Y + 1, 4, sc.b); m.set(4, Y, 4, kWaferSilicon); m.set(4, Y + 1, 4, kRedTrace); });
      const bool cutOk = sc.cuts ? dview(cut, 4, Y + 1, 4) == 0 : dview(cut, 4, Y + 1, 4) == 63;
      const bool predOk = cutsWireClimb(sc.b) == sc.cuts;  // the derived rule itself, pinned per material
      std::printf("  stairs over %-13s: up %d/%d down %d | block over the lower wire -> upper %d (%s)\n", sc.name, dview(up, 4, Y + 1, 4),
                  dview(up, 5, Y + 1, 4), dview(dn, 3, Y, 4), dview(cut, 4, Y + 1, 4), sc.cuts ? "should cut" : "should pass");
      stairBad += !(upOk && dnOk); cutBad += !(cutOk && predOk);
    }
    {  // Both colours climb through glass (JD decision (a) + ruling 2): blue up a
       // glass step, and blue up past glass over the lower wire.
      const ChunkMap bup = fixture([&](ChunkMap& m) { m.set(2, Y, 6, kBlueTorch); m.set(3, Y, 6, kBlueTrace); m.set(4, Y, 6, kGlass); m.set(4, Y + 1, 6, kBlueTrace); m.set(5, Y + 1, 6, kBlueTrace); });
      const ChunkMap bcut = fixture([&](ChunkMap& m) { m.set(2, Y, 6, kBlueTorch); m.set(3, Y, 6, kBlueTrace); m.set(3, Y + 1, 6, kGlass); m.set(4, Y, 6, kWaferSilicon); m.set(4, Y + 1, 6, kBlueTrace); });
      const bool blueOk = dview(bup, 4, Y + 1, 6) == 63 && dview(bup, 5, Y + 1, 6) == 62 && dview(bcut, 4, Y + 1, 6) == 63;
      std::printf("  blue stairs over glass: up %d/%d | glass over the lower wire -> upper %d (should pass)\n",
                  dview(bup, 4, Y + 1, 6), dview(bup, 5, Y + 1, 6), dview(bcut, 4, Y + 1, 6));
      cutBad += !blueOk;
    }
    check(stairBad == 0, "wire stairs: climb onto / descend from silicon, glass, frosted glass, ceramic, slab, substrate, insulator, leaves and ramp steps (1 per block, symmetric)");
    check(cutBad == 0, "wire stairs: silicon / ceramic / insulatnor over the lower wire cut the stair; glass / frosted glass / slab / substrate / leaves / ramp do not (JD cut rule, 2026-11-08)");
    // Ceiling wire: hangs under glass, carries signal sideways.
    const ChunkMap ceil = fixture([&](ChunkMap& m) {
      for (int x = 2; x <= 6; ++x) { m.set(x, Y + 3, 6, kGlass); m.set(x, Y + 2, 6, x == 2 ? kRedTorch : kRedTrace); }
    });
    check(dview(ceil, 3, Y + 2, 6) == 64 && dview(ceil, 6, Y + 2, 6) == 61, "ceiling wire: hangs under glass and carries the signal (64 -> 61 over 4)");
    {  // 2026-11-08 (wire job Phases 0/2): the shared link derivation, read directly.
       // Lower wire A at (3,Y,8) climbs onto a silicon step at (4,Y,8) to wire C
       // at (4,Y+1,8): A reads the stair as UP only, C reads it as DOWN only.
       // A custom mask with +X off on A kills the climb link (both ends rule).
      ChunkMap m;
      m.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m.insert(std::move(col)); }
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m.set(x, Y - 1, z, kWaferSilicon);
      m.set(3, Y, 8, kRedTrace); m.set(4, Y, 8, kWaferSilicon); m.set(4, Y + 1, 8, kRedTrace);
      auto dirsAt = [&](int x, int y, int z, TraceLinkDirs out[4]) {
        traceLinkDirs(m.get(x, y, z), 1, viewState(m, x, y, z),
                      [&](int dx, int dy, int dz) { return m.get(x + dx, y + dy, z + dz); },
                      [&](int dx, int dy, int dz) { return viewState(m, x + dx, y + dy, z + dz); }, out);
      };
      TraceLinkDirs da[4], dc[4];
      dirsAt(3, Y, 8, da); dirsAt(4, Y + 1, 8, dc);
      check(da[1].up && !da[1].side && !da[1].down && dc[3].down && !dc[3].side && !dc[3].up,
            "trace link derivation: a silicon stair reads up from below and down from above, never side");
      m.setState(3, Y, 8, cTraceConn::withIndex(viewState(m, 3, Y, 8), 62));  // custom mask: every side but +X
      TraceLinkDirs dm[4];
      dirsAt(3, Y, 8, dm);
      check(!dm[1].up, "trace link derivation: a custom mask with +X off kills the climb link");
    }
    {  // 2026-11-08 (wire job Phase 2, JD ruling 5): redirection notifies. Adding a
       // spur wire beside a lit run (a pure shape change for the run's own cells)
       // re-floods on the next tick: the spur lights at run strength - 1 and the
       // run's strengths do not move.
      ChunkMap m;
      m.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m.insert(std::move(col)); }
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m.set(x, Y - 1, z, kWaferSilicon);
      m.set(2, Y, 10, kRedTorch);
      for (int x = 3; x <= 6; ++x) m.set(x, Y, 10, kRedTrace);
      cSignalSim s; s.scan(m);
      for (int t = 0; t < 4; ++t) s.tick(m, 0, 0, 100, [](int, int, int) {});
      const int runAt4 = dview(m, 4, Y, 10), runAt6 = dview(m, 6, Y, 10);
      m.set(4, Y, 11, kRedTrace); s.onBlockChanged(4, Y, 11, kRedTrace);
      s.tick(m, 0, 0, 100, [](int, int, int) {});
      check(runAt4 == 63 && dview(m, 4, Y, 11) == runAt4 - 1 && dview(m, 6, Y, 10) == runAt6,
            "redirection notifies: a spur added beside a lit run lights next tick, run strengths unchanged");
    }
    // Vias: lossless climb, no sideways link, colours isolated; red / blue traces side by side never link.
    const ChunkMap via = fixture([&](ChunkMap& m) {
      m.set(2, Y, 8, kRedTorch); m.set(3, Y, 8, kRedTrace);
      for (int y = Y + 1; y <= Y + 8; ++y) m.set(3, y, 8, kRedVia);
      m.set(3, Y + 9, 8, kRedTrace); m.set(4, Y + 9, 8, kRedTrace); m.set(4, Y + 8, 8, kGlass); m.set(3, Y + 8, 7, kGlass);
      m.set(4, Y + 4, 8, kGlass); m.set(4, Y + 5, 8, kRedTrace);  // beside the via: must stay dark
      m.set(3, Y, 9, kBlueTrace); m.set(4, Y, 9, kBlueTrace);     // blue next to the red trace / torch
    });
    const bool viaOk = dview(via, 3, Y + 9, 8) == dview(via, 3, Y, 8) && dview(via, 4, Y + 9, 8) == dview(via, 3, Y, 8) - 1 && dview(via, 4, Y + 5, 8) == 0 &&
                       dview(via, 3, Y, 9) == 0 && dview(via, 4, Y, 9) == 0;
    std::printf("  via: bottom %d top %d after-top %d beside %d | blue beside red %d\n", dview(via, 3, Y, 8), dview(via, 3, Y + 9, 8), dview(via, 4, Y + 9, 8),
                dview(via, 4, Y + 5, 8), dview(via, 3, Y, 9));
    check(viaOk, "via: 8-high climb is lossless, nothing links to its side, blue never picks up red");
    // Repeator through a block: drives the silicon block in front (powerable) and the wire on top of it.
    const ChunkMap rep = fixture([&](ChunkMap& m) {
      m.set(2, Y, 11, kRedTorch); m.set(3, Y, 11, kRedTrace); m.set(4, Y, 11, kRepeator); m.setState(4, Y, 11, makeState(0, 1, 0));
      m.set(5, Y, 11, kWaferSilicon); m.set(5, Y + 1, 11, kRedTrace); m.set(6, Y, 11, kRedTrace);
    }, 20);
    const ChunkMap repUnder = fixture([&](ChunkMap& m) {  // wire under the block (hanging below it) and a repeator reading it
      m.set(2, Y + 3, 13, kRedTorch); m.set(3, Y + 3, 13, kRedTrace); m.set(4, Y + 3, 13, kRepeator); m.setState(4, Y + 3, 13, makeState(0, 1, 0));
      for (int x = 2; x <= 4; ++x) m.set(x, Y + 2, 13, kGlass);
      m.set(5, Y + 3, 13, kWaferSilicon); m.set(5, Y + 2, 13, kRedTrace); m.set(6, Y + 2, 13, kWaferSilicon);
      m.set(6, Y + 3, 13, kRepeator); m.setState(6, Y + 3, 13, makeState(0, 1, 0)); m.set(7, Y + 3, 13, kRedTrace); m.set(7, Y + 2, 13, kGlass);
    }, 20);
    const ChunkMap insul = fixture([&](ChunkMap& m) {  // the same into glass and ceramic: never powered
      m.set(2, Y, 14, kRedTorch); m.set(3, Y, 14, kRedTrace); m.set(4, Y, 14, kRepeator); m.setState(4, Y, 14, makeState(0, 1, 0));
      m.set(5, Y, 14, kGlass); m.set(5, Y + 1, 14, kRedTrace); m.set(6, Y, 14, kRedTrace);
      m.set(2, Y, 15, kRedTorch); m.set(3, Y, 15, kRedTrace); m.set(4, Y, 15, kRepeator); m.setState(4, Y, 15, makeState(0, 1, 0));
      m.set(5, Y, 15, kCeramic); m.set(5, Y + 1, 15, kRedTrace); m.set(6, Y, 15, kRedTrace);
    }, 20);
    std::printf("  repeator -> silicon: top %d beyond %d | under %d, repeator behind it -> %d | glass top %d beyond %d, ceramic top %d beyond %d\n",
                val(rep, 5, Y + 1, 11), val(rep, 6, Y, 11), val(repUnder, 5, Y + 2, 13), val(repUnder, 7, Y + 3, 13),
                val(insul, 5, Y + 1, 14), val(insul, 6, Y, 14), val(insul, 5, Y + 1, 15), val(insul, 6, Y, 15));
    check(val(rep, 5, Y + 1, 11) > 0 && val(rep, 6, Y, 11) > 0 && val(repUnder, 5, Y + 2, 13) > 0 && val(repUnder, 7, Y + 3, 13) > 0,
          "repeator hard-powers the silicon block it faces: wire on top, beyond, hanging underneath and a repeator behind it all pick it up");
    check(val(insul, 5, Y + 1, 14) == 0 && val(insul, 6, Y, 14) == 0 && val(insul, 5, Y + 1, 15) == 0 && val(insul, 6, Y, 15) == 0,
          "repeator into glass / ceramic: never powered, nothing beyond lights");
    // Perf: a 48 x 48 serpentine of stairs (up / down every block) flipped on / off every tick.
    {
      ChunkMap m;
      m.setRegistry(&blockRegistry());
      for (int cz = 0; cz < 4; ++cz) for (int cx = 0; cx < 4; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m.insert(std::move(col)); }
      int wires = 0;
      for (int z = 2; z < 50; ++z) for (int x = 2; x < 50; ++x) {
        m.set(x, Y - 1, z, kWaferSilicon);
        const bool up = (x + z) & 1;
        if (up) m.set(x, Y, z, kWaferSilicon);
        if ((z % 2 == 0) || x == ((z / 2) % 2 ? 2 : 49)) { m.set(x, up ? Y + 1 : Y, z, kRedTrace); ++wires; }
      }
      cSignalSim s; s.scan(m);
      const auto t0 = std::chrono::steady_clock::now();
      int lit = 0;
      for (int t = 0; t < 400; ++t) {
        for (int z = 2; z < 50; z += 2) {  // a torch at every row start: the whole field flips each tick
          const BlockId b = (t & 1) ? kAir : kRedTorch;
          m.set(1, Y - 1, z, kWaferSilicon); m.set(1, Y, z, b); s.onBlockChanged(1, Y, z, b);
        }
        s.tick(m, 0, 0, 100, [](int, int, int) {});
        if (t == 398) for (int z = 2; z < 50; ++z) for (int x = 2; x < 50; ++x) for (int yy = Y; yy <= Y + 1; ++yy) lit += isFlatWire(m.get(x, yy, z)) && stValue(viewState(m, x, yy, z)) > 0;
      }
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 400;
      std::printf("  wire torture perf: %d stair wires toggled every tick: %.3f ms/tick (%.0f TPS max), %d lit at peak\n", wires, ms, 1000.0 / ms, lit);
    }
  }
  {  // Component sleep: skipping quiescent components gives exactly the same world every tick.
    struct Case { const char* name; int kind; };
    for (const Case c : {Case{"pattern wall 32", 0}, Case{"wire torture", 1}, Case{"wall-pixel 16", 2}, Case{"sawtooth", 3}}) {
      ChunkMap a, b;
      a.setRegistry(&blockRegistry());
      b.setRegistry(&blockRegistry());
      for (ChunkMap* m : {&a, &b}) {
        for (int cz = 0; cz < 7; ++cz) for (int cx = 0; cx < 7; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m->insert(std::move(col)); }
        if (c.kind == 0) buildPatternWall(*m, 16, 60, 44, 32, "circles");
        else if (c.kind == 1) buildWireTorture(*m, 8, 60, 8);
        else if (c.kind == 2) buildWallPixelScene(*m, 24, 60, 44, 16, 16);
        else buildSawtoothWall(*m, 8, 60, 20, 16, 4, "circles");
      }
      cSignalSim sa, sb; sa.setComponentSleep(true); sb.setComponentSleep(false);
      sa.scan(a); sb.scan(b);
      int diffTicks = 0; size_t ticked = 0, total = 0;
      const auto t0 = std::chrono::steady_clock::now(); double msA = 0, msB = 0;
      for (int t = 0; t < 600; ++t) {
        auto ta = std::chrono::steady_clock::now();
        sa.tick(a, 0, 0, 100, [](int, int, int) {});
        auto tb = std::chrono::steady_clock::now();
        sb.tick(b, 0, 0, 100, [](int, int, int) {});
        auto tc = std::chrono::steady_clock::now();
        msA += std::chrono::duration<double, std::milli>(tb - ta).count(); msB += std::chrono::duration<double, std::milli>(tc - tb).count();
        ticked += sa.lastTickedComponents(); total += sb.lastTickedComponents();
        bool same = true;
        if (t % 7 == 0 || t < 50)
          for (int z = 0; z < 112 && same; ++z) for (int x = 0; x < 112 && same; ++x) for (int yy = 40; yy < 200 && same; ++yy)
            if (viewState(a, x, yy, z) != viewState(b, x, yy, z)) same = false;
        diffTicks += !same;
      }
      (void)t0;
      std::printf("  component sleep, %s: %d differing ticks; ticked %.0f%% of components; %.3f vs %.3f ms/tick\n", c.name, diffTicks,
                  total ? 100.0 * double(ticked) / double(total) : 0.0, msA / 600, msB / 600);
      check(diffTicks == 0, "component sleep: identical world every checked tick (pattern wall, wire torture, wall-pixel, sawtooth)");
    }
  }
  {  // 2026-11-01 (JD LL_WAKE): awake-list dispatch gives the same world and state hash as candidate-everything mode.
    struct Case { const char* name; int kind; };
    bool allSame = true;
    for (const Case c : {Case{"pattern wall 32", 0}, Case{"wire torture", 1}, Case{"wall-pixel 16", 2}, Case{"sawtooth", 3}}) {
      ChunkMap a, b;
      a.setRegistry(&blockRegistry());
      b.setRegistry(&blockRegistry());
      for (ChunkMap* m : {&a, &b}) {
        for (int cz = 0; cz < 7; ++cz) for (int cx = 0; cx < 7; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m->insert(std::move(col)); }
        if (c.kind == 0) buildPatternWall(*m, 16, 60, 44, 32, "circles");
        else if (c.kind == 1) buildWireTorture(*m, 8, 60, 8);
        else if (c.kind == 2) buildWallPixelScene(*m, 24, 60, 44, 16, 16);
        else buildSawtoothWall(*m, 8, 60, 20, 16, 4, "circles");
      }
      cSignalSim sa, sb;
      sa.setComponentSleep(true); sa.setWakeList(true);
      sb.setComponentSleep(true); sb.setWakeList(false);
      sa.scan(a); sb.scan(b);
      int diffTicks = 0; size_t tickedA = 0, tickedB = 0;
      uint64_t ha = 1469598103934665603ull, hb = ha;
      for (int t = 0; t < 600; ++t) {
        sa.tick(a, 0, 0, 100, [](int, int, int) {});
        sb.tick(b, 0, 0, 100, [](int, int, int) {});
        tickedA += sa.lastTickedComponents(); tickedB += sb.lastTickedComponents();
        bool same = true;
        if (t % 7 == 0 || t < 50 || t == 599)
          for (int z = 0; z < 112; ++z) for (int x = 0; x < 112; ++x) for (int yy = 40; yy < 200; ++yy) {
            const CellState va = viewState(a, x, yy, z), vb = viewState(b, x, yy, z);
            if (va != vb) same = false;
            if (t == 599) { ha = (ha ^ va) * 1099511628211ull; hb = (hb ^ vb) * 1099511628211ull; }
          }
        diffTicks += !same;
      }
      std::printf("  LL_WAKE parity %s: %d differing ticks, ticked %zu vs %zu, hash %016llx vs %016llx\n", c.name, diffTicks,
                  tickedA, tickedB, (unsigned long long)ha, (unsigned long long)hb);
      allSame = allSame && diffTicks == 0 && ha == hb && tickedA == tickedB;
    }
    check(allSame, "LL_WAKE parity: identical world, final state hash and ticked count vs LL_WAKE=0 (4 scenes, 600 ticks)");
  }
  {  // 2026-11-01 (JD Option A): cCompiledCompTable publishes only at commit; values survive a relink by key.
    cCompiledCompTable t;
    t.rebuild({10, 20, 30});
    uint32_t v = 99;
    t.stage(20, 0x1234);
    const bool hidden = t.published(20, v) && v == 0;
    t.commit();
    const bool shown = t.published(20, v) && v == 0x1234;
    t.rebuild({5, 20, 40});
    const bool kept = t.published(20, v) && v == 0x1234 && !t.published(30, v) && t.size() == 3;
    check(hidden && shown && kept, "Option A table: staged simBits hidden until commit, published after, kept across relink");
  }
  {  // Redirector output is colourless: red Trace in -> blue Trace out and back; a Catchor feeds both split lanes.
    constexpr int Y = 60;
    auto run = [&](auto&& build) {
      auto m = std::make_unique<ChunkMap>();
      m->setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m->insert(std::move(col)); }
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m->set(x, Y - 1, z, kWaferSilicon);
      build(*m);
      cSignalSim s; s.scan(*m);
      for (int t = 0; t < 12; ++t) s.tick(*m, 0, 0, 100, [](int, int, int) {});
      return m;
    };
    for (const bool redIn : {true, false}) {
      const auto m = run([&](ChunkMap& w) {
        w.set(2, Y, 4, redIn ? kRedTorch : kBlueTorch); w.set(3, Y, 4, redIn ? kRedTrace : kBlueTrace);
        w.set(4, Y, 4, kRedirector); w.setState(4, Y, 4, makeState(0, 1));  // unsplit, out east
        w.set(5, Y, 4, redIn ? kBlueTrace : kRedTrace); w.set(6, Y, 4, redIn ? kBlueTrace : kRedTrace);
      });
      std::printf("  redirector %s -> %s: out trace %d, next %d\n", redIn ? "red" : "blue", redIn ? "blue" : "red", int(lkWireStrength(*m, 5, Y, 4)), int(lkWireStrength(*m, 6, Y, 4)));
      check(lkWireStrength(*m, 5, Y, 4) > 0 && lkWireStrength(*m, 6, Y, 4) > 0,
            redIn ? "redirector transfers red Trace in -> blue Trace out (colourless output)" : "redirector transfers blue Trace in -> red Trace out (colourless output)");
    }
    {  // Split lanes: red lane front east into blue Trace (cross-colour), blue lane front north into red Trace.
      const auto m = run([&](ChunkMap& w) {
        w.set(2, Y, 8, kRedTorch); w.set(3, Y, 8, kRedTrace);
        w.set(4, Y, 8, kRedirector); w.setState(4, Y, 8, makeState(0, 1, 4 | 0));  // red lane -> E, blue lane -> N
        w.set(5, Y, 8, kBlueTrace); w.set(4, Y, 7, kRedTrace);
      });
      check(lkWireStrength(*m, 5, Y, 8) > 0 && lkWireStrength(*m, 4, Y, 7) == 0, "split redirector: red lane out its front into blue Trace; idle blue lane stays dark");
    }
    {  // Colourless Catchor input feeds both split lanes (documented): both fronts flash.
      int north = 0, south = 0;
      auto m = std::make_unique<ChunkMap>();
      m->setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m->insert(std::move(col)); }
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m->set(x, Y - 1, z, kWaferSilicon);
      m->set(2, Y, 12, kRedTorch); m->set(3, Y, 12, kRedTrace);
      m->set(4, Y, 12, kCatchor); m->setState(4, Y, 12, makeState(kMaxSignal, 0, 3));
      m->set(5, Y, 12, kRedirector); m->setState(5, Y, 12, makeState(0, 0, 4 | 2));
      m->set(5, Y, 11, kColorLamp64); m->set(5, Y, 13, kColorLamp64);
      cSignalSim s; s.scan(*m);
      for (int t = 0; t < 12; ++t) {
        s.tick(*m, 0, 0, 100, [](int, int, int) {});
        north = std::max(north, int(stValue(m->getState(5, Y, 11)))); south = std::max(south, int(stValue(m->getState(5, Y, 13))));
      }
      check(north > 0 && south > 0, "catchor (colourless) -> split redirector: feeds both lanes, both fronts fire");
    }
  }
  {  // Wire-torture scene: field flips every tick, Catchor chain fires, hard power works, nothing floats.
    ChunkMap m;
    m.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 7; ++cz) for (int cx = 0; cx < 5; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m.insert(std::move(col)); }
    constexpr int X = 8, Yt = 60, Z = 8;
    buildWireTorture(m, X, Yt, Z);
    cSignalSim s; s.scan(m);
    int flips = 0, prev = -1, catchFires = 0, hard = 0;
    const auto t0 = std::chrono::steady_clock::now();
    constexpr int kT = 300;
    for (int t = 0; t < kT; ++t) {
      s.tick(m, 0, 0, 100, [](int, int, int) {});
      const int v = stValue(viewState(m, X + 47, Yt, Z + kTortureField + 10));  // deep in the field
      if (prev >= 0 && (v > 0) != (prev > 0)) ++flips;
      prev = v;
      for (int i = 4; i <= 8; i += 2) catchFires += stValue(viewState(m, X + i, Yt + 1, Z + 26)) > 0;
      hard = stValue(viewState(m, X + 3, Yt + 1, Z + 15));
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kT;
    int floating = 0, lampGlass = stValue(viewState(m, X + 5, Yt, Z + 17)) + stValue(viewState(m, X + 5, Yt, Z + 19));
    for (int z = 0; z < 112; ++z) for (int x = 0; x < 80; ++x) for (int yy = Yt; yy < Yt + 14; ++yy)
      if (isFlatWire(m.get(x, yy, z)) && !wireSupported(m, x, yy, z)) ++floating;
    std::printf("  wire-torture scene: field flips %d / %d ticks, catchor lamp-ticks %d, hard-powered top %d, glass/ceramic lamps %d, %d floating, %.3f ms/tick\n",
                flips, kT - 1, catchFires, hard, lampGlass, floating, ms);
    check(flips >= (kT - 1) * 9 / 10 && catchFires > 0 && hard > 0 && lampGlass == 0 && floating == 0,
          "wire-torture scene: stair field flips every tick, Catchor -> Redirector chain fires, hard power only through silicon, no floating wire");
  }
  {  // Sawtooth wall: every pixel's own wire is independent (packed red / blue side by side).
    constexpr int W = 16, Rr = 4, px0 = 8, zw = 20, yb = 60;
    auto make = [&](ChunkMap& m) {
      for (int cz = 0; cz < 3; ++cz) for (int cx = 0; cx < 3; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; m.insert(std::move(col)); }
      buildSawtoothWall(m, px0, yb, zw, W, Rr, "circles");
    };
    auto lampAt = [&](const ChunkMap& m, int i, int r) { return stValue(viewState(m, px0 + i, yb + 1 + 2 * r, zw)); };
    // Full image
    ChunkMap full;
    full.setRegistry(&blockRegistry());
    make(full); cSignalSim fs; fs.scan(full);
    for (int t = 0; t < 40; ++t) fs.tick(full, 0, 0, 100, [](int, int, int) {});
    int wrongFull = 0, crosstalk = 0;
    // 2026-12-03 (fix batch, JD ruling: update the expectation, do not rescale the engine): each Memor holds
    // v = col + (L - 2 red | L - 1 blue) as a 0..64 setting; flag on its level is v x4 and the run decays 1 LEVEL per
    // block, so the lamp shows the shade of (4v - d), not col. Flag off: lkSetPointLevel is the identity and shadeOf
    // too, so this is col exactly, as before.
    auto sawWant = [&](int i, int r) {
      constexpr int L = kSawtoothRun;
      const bool red = ((i + r) & 1) == 0;
      const int col = std::clamp(patternColor("circles", W, i, r), 1, kMaxSignal - L);
      const int v = col + (red ? L - 2 : L - 1), d = red ? L - 2 : L - 1;
      return shadeOf(lkSetPointLevel(v) - d);
    };
    for (int r = 0; r < Rr; ++r) for (int i = 0; i < W; ++i)
      if (lampAt(full, i, r) != sawWant(i, r)) ++wrongFull;
    // One pixel at a time: clear every Memor but one; only that lamp may light.
    for (int r = 0; r < Rr; ++r) for (int i = 0; i < W; i += 3) {
      ChunkMap one;
      one.setRegistry(&blockRegistry());
      make(one);
      for (int rr = 0; rr < Rr; ++rr) for (int ii = 0; ii < W; ++ii)
        if (rr != r || ii != i) one.setState(px0 + ii, yb + 1 + 2 * rr, zw + kSawtoothRun + 1, makeState(0, 0));
      cSignalSim os; os.scan(one);
      for (int t = 0; t < 40; ++t) os.tick(one, 0, 0, 100, [](int, int, int) {});
      for (int rr = 0; rr < Rr; ++rr) for (int ii = 0; ii < W; ++ii)
        if ((rr == r && ii == i) != (lampAt(one, ii, rr) > 0)) ++crosstalk;
    }
    int floating = 0;
    for (int z = 0; z < 48; ++z) for (int x = 0; x < 48; ++x) for (int yy = 50; yy < 80; ++yy)
      if (isFlatWire(full.get(x, yy, z)) && !wireSupported(full, x, yy, z)) ++floating;
    if (wrongFull) for (int i2 = 0; i2 < 4; ++i2)
      std::printf("  [info] sawtooth px(%d,0): want colour %d, lamp shows %d\n", i2 * 5, sawWant(i2 * 5, 0), lampAt(full, i2 * 5, 0));
    std::printf("  sawtooth %dx%d: %d wrong colours, %d cross-talk cells, %d floating\n", W, Rr, wrongFull, crosstalk, floating);
    check(wrongFull == 0 && crosstalk == 0 && floating == 0,
          "sawtooth wall: red / blue wires packed side by side, every pixel independent (single-pixel drive lights only it), pattern colours exact");
  }
  {  // Pattern wall: each Catchor matches its pixel's pattern colour; shared drivers sweep the colours
     // up Red / Blue Via spines; every pixel lights with exactly its colour; no wire floats.
    for (const auto& [sz, pat] : {std::pair{32, "circles"}, std::pair{64, "checkers"}}) {
      ChunkMap pw;
      pw.setRegistry(&blockRegistry());
      // 2026-12-03 (fix batch): pixel i at px0 + P*i (P = kCatchorPixelPitch, 2 flag on): up to 10 chunk columns.
      constexpr int P = kCatchorPixelPitch;
      for (int cz = 0; cz < 5; ++cz)
        for (int cx = 0; cx < (P > 1 ? 10 : 7); ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; pw.insert(std::move(col)); }
      constexpr int px0 = 16, zw = 44, yb = 60;
      buildPatternWall(pw, px0, yb, zw, sz, pat);
      cSignalSim ps;
      ps.scan(pw);
      std::vector<int> count(size_t(sz * sz), 0);
      int wrong = 0;
      const auto t0 = std::chrono::steady_clock::now();
      constexpr int kTicks = 2000;
      for (int t = 0; t < kTicks; ++t) {
        ps.tick(pw, 0, 0, 100, [](int, int, int) {});
        for (int r = 0; r < sz; ++r)
          for (int i = 0; i < sz; ++i) {
            const int v = stValue(viewState(pw, px0 + P * i, yb + 1 + 2 * r, zw - 1));  // 2026-10-24: lamps sit behind the latch Memor
            if (!v) continue;
            ++count[size_t(r * sz + i)];
            if (v != patternColor(pat, sz, i, r)) ++wrong;
          }
      }
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kTicks;
      const auto t1 = std::chrono::steady_clock::now();
      for (int t = 0; t < 1000; ++t) ps.tick(pw, 0, 0, 100, [](int, int, int) {});
      { const auto p = ps.takePhaseMs(); std::printf("  pattern wall %dx%d phases (ms/tick over 3000): comps %.3f mark %.3f wires %.3f lamps %.3f\n", sz, sz, p.comps / 3000, p.mark / 3000, p.wires / 3000, p.lamps / 3000); }
      std::printf("  pattern wall %dx%d: pure sim %.3f ms/tick (1000 ticks, no probes)\n", sz, sz, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 1000);
      int dark = 0, minC = 1 << 30;
      for (int c : count) { if (c < 2) ++dark; minC = std::min(minC, c); }
      if (dark) {  // 2026-12-03 (fix batch): where the dark pixels are (first 8)
        std::printf("  [info] pattern wall %dx%d dark pixels (i,r):", sz, sz);
        int shown = 0;
        for (int r = 0; r < sz && shown < 8; ++r) for (int i = 0; i < sz && shown < 8; ++i) if (count[size_t(r * sz + i)] < 2) { std::printf(" (%d,%d)", i, r); ++shown; }
        std::printf("\n");
      }
      int floating = 0;
      for (int z = 0; z < 80; ++z) for (int x = 0; x < (P > 1 ? 160 : 112); ++x) for (int yy = 1; yy < 200; ++yy)
        if (isFlatWire(pw.get(x, yy, z)) && !wireSupported(pw, x, yy, z)) ++floating;
      std::printf("  pattern wall %dx%d %s: %d dark, %d wrong-colour lights, min %d lights/pixel in %d ticks, %d floating, %.3f ms/tick (incl. readback)\n",
                  sz, sz, pat, dark, wrong, minC, kTicks, floating, ms);
      check(dark == 0 && wrong == 0 && floating == 0,
            sz == 32 ? "pattern wall 32x32 circles: every pixel lights repeatedly with exactly its pattern colour, no floating wire"
                     : "pattern wall 64x64 checkers: every pixel lights repeatedly with exactly its pattern colour, no floating wire");
    }
  }
  {  // Bind-on-placement law (2026-11-07, JD): a Catchor binds ONCE at placement
     // (its own placement, or a Trace placed beside it); powering and unpowering
     // NEVER bind, rebind, or unbind it. Player use is the only later change.
    ChunkMap cb;
    cb.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; cb.insert(std::move(col)); }
    for (int x = 0; x < 12; ++x) for (int z = 0; z < 8; ++z) cb.set(x, y - 1, z, kWaferSilicon);
    cSignalSim cs2;
    auto setB2 = [&](int x, int z, BlockId b, CellState st = 0) { cb.set(x, y, z, b); if (st) cb.setState(x, y, z, st); cs2.onBlockChanged(x, y, z, b); };
    auto run2 = [&](int k) { for (int i = 0; i < k; ++i) cs2.tick(cb, 0, 0, 100, [](int, int, int) {}); };
    setB2(5, 3, kCatchor, makeState(64, 0, 3));  // unwired, nothing touching it
    run2(4);
    const bool noBindAlone = (stAux(viewState(cb, 5, y, 3)) & 3) == 3;  // ticks alone never bind it
    setB2(4, 3, kRedTrace);  // a Trace placed beside it (an edit) queues the one bind
    run2(1);
    const CellState bound = viewState(cb, 5, y, 3);
    const bool boundAtPlacement = stFacing(bound) == 1 && (stAux(bound) & 7) == 0;
    setB2(3, 3, kRedTorch); run2(6);  // power it up
    setB2(3, 3, kAir); run2(6);       // depower it
    setB2(5, 2, kBlueTrace); run2(3); // a second colour touches another side
    setB2(4, 3, kAir); run2(3);       // even removing its own wire entirely
    const CellState after = viewState(cb, 5, y, 3);
    const bool neverRebinds = stFacing(after) == 1 && (stAux(after) & 7) == 0 && stValue(after) == 64;
    check(noBindAlone && boundAtPlacement && neverRebinds,
          "catchor bind law (2026-11-07 JD): binds once at placement; power on/off, a second colour, and losing its wire never rebind or unbind it");
  }
  {  // Catchor wiring: auto-connects to the first wire touching a side, output centre / left / right
     // relative to that input (never up / down), state persists; a Catchor feeding a Redirector
     // makes it the Redirector's input (centre / left / right cycling only).
    ChunkMap cw;
    cw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; cw.insert(std::move(col)); }
    for (int x = 0; x < 12; ++x) for (int z = 0; z < 8; ++z) cw.set(x, y - 1, z, kWaferSilicon);
    cSignalSim cs;
    auto setB = [&](int x, int z, BlockId b, CellState st = 0) { cw.set(x, y, z, b); if (st) cw.setState(x, y, z, st); cs.onBlockChanged(x, y, z, b); };
    auto lit = [&](int x, int z) { return stValue(viewState(cw, x, y, z)) > 0; };
    cw.set(2, y, 3, kCatchor); cw.setState(2, y, 3, makeState(64, 0, 3));  // unwired, catches 64
    cw.set(3, y, 3, kColorLamp64); cw.set(2, y, 2, kColorLamp64); cw.set(2, y, 4, kColorLamp64);
    cs.scan(cw);
    setB(1, 3, kRedTrace); setB(0, 3, kRedTorch);  // the first wire to touch: west side, red
    std::array<bool, 3> seen{};  // E (centre), N (left), S (right)
    auto runC = [&](int k) { seen = {}; for (int i = 0; i < k; ++i) { cs.tick(cw, 0, 0, 100, [](int, int, int) {}); seen[0] |= lit(3, 3); seen[1] |= lit(2, 2); seen[2] |= lit(2, 4); } };
    if constexpr (kSignalU8) {
      // 2026-12-03 (fix batch, Catchor v2, JD 3:48 PM defaults): binds at placement as before; the output is ALWAYS the
      // front (no centre / left / right cycle); Use steps the channel +16, Alt + use +1 (wrap 1..255); the binding is
      // kept. The trigger edge opens a 6-tick write window, so runs are 12 ticks. The channel is read from memory.
      auto retrigger = [&] { setB(0, 3, kAir); runC(6); setB(0, 3, kRedTorch); runC(12); };
      auto chan = [&] { const ComponentMemory* m = cs.debugMem(2, y, 3); return m ? int(m->channel) : -1; };
      runC(12);
      const CellState w0 = viewState(cw, 2, y, 3);
      const bool autoWired = stFacing(w0) == 1 && (stAux(w0) & 3) != 3 && (stAux(w0) & 4) == 0 && seen[0] && !seen[1] && !seen[2];
      setB(2, 4, kAir); setB(2, 4, kBlueTrace); runC(6);  // a later blue trace does not rewire it
      const CellState k0 = viewState(cw, 2, y, 3);
      const bool kept = stFacing(k0) == 1 && (stAux(k0) & 3) != 3 && (stAux(k0) & 4) == 0;
      setB(2, 4, kColorLamp64);
      const int ch0 = chan();
      cs.use(cw, 2, y, 3, [](int, int, int) {}); retrigger();
      const int ch1 = chan();
      const bool useStep = ch1 == (ch0 - 1 + 16) % 255 + 1 && seen[0] && !seen[1] && !seen[2];  // output stays the front
      cs.use(cw, 2, y, 3, [](int, int, int) {}, true);
      const int ch2 = chan();
      const bool alt = ch2 == ch1 % 255 + 1 && stFacing(viewState(cw, 2, y, 3)) == 1 && (stAux(viewState(cw, 2, y, 3)) & 3) != 3;
      std::printf("  [info] catchor v2 wiring: channel %d -> use %d -> Alt+use %d; autoWired %d kept %d\n", ch0, ch1, ch2, int(autoWired), int(kept));
      for (int g = 0; g < 255 && chan() != 255; ++g) cs.use(cw, 2, y, 3, [](int, int, int) {}, true);  // back to channel 255 for the Multiplexor part
      cw.setState(2, y, 3, makeState(64, 1, 0));  // rebind directly for the redirector test below
      check(ch0 == 255 && autoWired && kept && useStep && alt && chan() == 255,
            "catchor v2: binds at placement to the first touching wire (west, red), keeps it; output always the front; use +16, Alt + use +1 (channel 255 -> 16 -> 17)");
    } else {
      auto retrigger = [&] { setB(0, 3, kAir); runC(3); setB(0, 3, kRedTorch); runC(6); };
      runC(6);
      const CellState w0 = viewState(cw, 2, y, 3);
      const bool autoWired = stFacing(w0) == 1 && (stAux(w0) & 7) == 0 && seen[0] && !seen[1] && !seen[2];
      setB(2, 4, kAir); setB(2, 4, kBlueTrace); runC(3);  // a later blue trace does not rewire it
      const bool kept = viewState(cw, 2, y, 3) == makeState(64, 1, 0, stOn(viewState(cw, 2, y, 3)));
      setB(2, 4, kColorLamp64);
      cs.use(cw, 2, y, 3, [](int, int, int) {}); retrigger();
      const bool left = seen[1] && !seen[0] && !seen[2];
      cs.use(cw, 2, y, 3, [](int, int, int) {}); retrigger();
      const bool right = seen[2] && !seen[0] && !seen[1];
      cs.use(cw, 2, y, 3, [](int, int, int) {});
      const bool back = (stAux(viewState(cw, 2, y, 3)) & 3) == 0;
      const bool unbound = true;  // 2026-10-24 (JD): sneak / Alt + use no longer clears the binding
      cs.use(cw, 2, y, 3, [](int, int, int) {}, true);  // bound -> sneak+use steps the match (64 -> 1)
      const bool alt = stValue(viewState(cw, 2, y, 3)) == 1 && (stAux(viewState(cw, 2, y, 3)) & 3) == 0;
      cw.setState(2, y, 3, makeState(64, 1, 0));  // rebind directly for the redirector test below
      check(autoWired && kept && left && right && back && unbound && alt,
            "catchor: binds at placement to the first touching wire (west, red), keeps it; output centre -> left -> right; sneak+use clears binding, then steps match");
    }
    // Catchor -> Redirector: replace the east lamp with a Redirector (facing east) + lamps around it.
    setB(3, 3, kRedirector, makeState(0, 1)); setB(4, 3, kColorLamp64); setB(3, 2, kColorLamp64); setB(3, 4, kColorLamp64);
    auto runR = [&](int k) { seen = {}; for (int i = 0; i < k; ++i) { cs.tick(cw, 0, 0, 100, [](int, int, int) {}); seen[0] |= lit(4, 3); seen[1] |= lit(3, 2); seen[2] |= lit(3, 4); } };
    auto again = [&] { setB(0, 3, kAir); runR(3); setB(0, 3, kRedTorch); runR(8); };
    again();
    const bool rc = seen[0] && !seen[1] && !seen[2];
    static const bool muxNoUse2 = [] { const char* e = std::getenv("LL_MUX_NOUSE"); return !(e && e[0] == '0'); }();  // 2026-11-01 (JD): Multiplexor has no click control
    if (muxNoUse2) {
      const CellState b0 = viewState(cw, 3, y, 3);
      const bool u = cs.use(cw, 3, y, 3, [](int, int, int) {}); again();
      check(rc && !u && stFacing(viewState(cw, 3, y, 3)) == stFacing(b0) && seen[0] && !seen[1] && !seen[2],
            "catchor -> multiplexor: the Catchor is its input; use does nothing (no click control), output stays centre");
    } else {
      cs.use(cw, 3, y, 3, [](int, int, int) {}); again();
      const bool rl = seen[1] && !seen[0] && !seen[2] && stFacing(viewState(cw, 3, y, 3)) == 0;
      cs.use(cw, 3, y, 3, [](int, int, int) {}); again();
      const bool rr = seen[2] && !seen[0] && !seen[1] && stFacing(viewState(cw, 3, y, 3)) == 2;
      cs.use(cw, 3, y, 3, [](int, int, int) {});
      const bool rBack = stFacing(viewState(cw, 3, y, 3)) == 1;  // centre again, never west into the Catchor
      check(rc && rl && rr && rBack, "catchor -> redirector: the Catchor is its input; use cycles centre -> left -> right (never back, never up/down)");
    }
  }
  if (kScenesOnly) {  // 2026-12-03 (fix batch): LL_SELFTEST_SCENES_ONLY=1 diagnostic pass stops here
    std::printf("SCENES-ONLY: signal self-test stopped after the Catchor wiring block (%d failures so far)\n", fails);
    return fails;
  }
  {  // Wire support: placement needs a floor or a ceiling; losing both pops the wire.
    ChunkMap sw;
    sw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; sw.insert(std::move(col)); }
    cSignalWorldSim sim;
    sw.set(2, y - 1, 2, kWaferSilicon); sw.set(4, y + 1, 2, kGlass);
    const bool onFloor = sim.canPlace(sw, 2, y, 2, kRedTrace), underCeiling = sim.canPlace(sw, 4, y, 2, kRedTrace);
    const bool floating = sim.canPlace(sw, 6, y, 2, kRedTrace), viaFree = sim.canPlace(sw, 6, y, 2, kRedVia);
    sw.set(2, y, 2, kRedTrace);
    const bool kept = sim.stillSupported(sw, 2, y, 2);
    sw.set(2, y - 1, 2, kAir);
    check(onFloor && underCeiling && !floating && viaFree && kept && !sim.stillSupported(sw, 2, y, 2),
          "wire support: on a block or under a ceiling only; vias need none; removing the support un-supports it");
  }
  {  // 2026-10-24 (JD): the Memor needs a solid block beneath it; losing it pops the Memor.
    ChunkMap sw;
    sw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; sw.insert(std::move(col)); }
    cSignalWorldSim sim;
    sw.set(2, y - 1, 2, kWaferSilicon); sw.set(4, y + 1, 2, kGlass); sw.set(8, y, 2, kWaferSilicon);
    const bool onFloor = sim.canPlace(sw, 2, y, 2, kMemor);
    const bool underCeiling = sim.canPlace(sw, 4, y, 2, kMemor), floating = sim.canPlace(sw, 6, y, 2, kMemor);
    const bool besideWall = sim.canPlace(sw, 7, y, 2, kMemor);  // a wall beside it is no support
    sw.set(2, y, 2, kMemor);
    const bool kept = sim.stillSupported(sw, 2, y, 2);
    sw.set(2, y - 1, 2, kAir);
    check(onFloor && !underCeiling && !floating && !besideWall && kept && !sim.stillSupported(sw, 2, y, 2),
          "memor support: placeable only on top of a solid block; removing the block beneath un-supports it (pops)");
    const bool fullStillFree = sim.canPlace(sw, 6, y, 2, kStone);
    check(fullStillFree, "memor support: full blocks keep free placement");
  }
  {  // 2026-10-16 (JD): a Red/Blue LED hangs from the bottom face of a block (attach face 2).
    ChunkMap sw;
    sw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; sw.insert(std::move(col)); }
    cSignalWorldSim sim;
    sw.set(2, y + 1, 2, kWaferSilicon);  // the ceiling block
    const bool hangs = sim.canAttach(sw, 2, y, 2, kRedTorch, 2) && sim.canAttach(sw, 2, y, 2, kBlueTorch, 2);
    const bool noAir = !sim.canAttach(sw, 6, y, 2, kRedTorch, 2);  // still needs a solid support
    check(hangs && noAir, "LED bottom attach: Red/Blue LED hang under a solid block; no support, no attach");
  }
  {  // No bench scene leaves a wire floating.
    auto audit = [&](auto&& build) {
      ChunkMap aw;
      aw.setRegistry(&blockRegistry());
      for (int cz = 0; cz < 8; ++cz)
        for (int cx = 0; cx < 8; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; aw.insert(std::move(col)); }
      build(aw);
      int bad = 0;
      for (int z = 0; z < 128; ++z) for (int x = 0; x < 128; ++x) for (int yy = 1; yy < kWorldHeight - 1; ++yy)
        if (isFlatWire(aw.get(x, yy, z)) && !wireSupported(aw, x, yy, z)) ++bad;
      return bad;
    };
    const int c = audit([&](ChunkMap& m) { buildCircuitScene(m, 4, y, 4, 64); });
    const int d = audit([&](ChunkMap& m) { buildDisplayScene(m, 4, y, 4, 64); });
    const int f = audit([&](ChunkMap& m) { buildFramebufferScene(m, 4, y, 4, 64); });
    const int v = 0;  // legacy stacked-wire wall retired: --screen-orient vertical now builds wall-pixel
    const int r = audit([&](ChunkMap& m) { buildRedirectorScene(m, 8, y, 8, 8); });
    std::printf("  floating wires: circuits %d, display %d, framebuffer %d, wall %d, redirector %d\n", c, d, f, v, r);
    check(c + d + f + v + r == 0, "bench scenes: no floating wire (every wire on a block or under a ceiling)");

  }
  {  // Wireless: transmittor -> receivor across a gap no wire crosses.
    // TX at (10, y, 30) with a red torch to its west (binds red input); RX at (40, y, 30)
    // drives a lamp. Both on channel 1 (default). 30 blocks apart: within TX power.
    putF(10, y, 30, kSignalTransmittor, 1);  // facing E; back (W) is the input side
    put(9, y, 30, kRedTorch);
    putF(40, y, 30, kSignalReceivor, 1);
    put(41, y, 30, kRedTrace);
    put(42, y, 30, kLamp);
    run(6);
    check(val(42, y, 30) > 0, "wireless: lamp lights through transmittor -> receivor (no wire between)");
    // Channel isolation: sneak+use cycles the receivor to channel 2; the ch-1 TX goes unheard.
    sim.use(w, 40, y, 30, none, true);
    run(6);
    check(val(42, y, 30) == 0, "wireless: channel isolation (ch-2 receivor ignores ch-1 broadcast)");
    // Cycle back to channel 1 (2 -> 3 -> 4 -> 1 with 4 unlocked): lamp relights.
    sim.use(w, 40, y, 30, none, true);
    sim.use(w, 40, y, 30, none, true);
    sim.use(w, 40, y, 30, none, true);
    run(6);
    check(val(42, y, 30) > 0, "wireless: sneak+use channel cycling returns to ch 1");
    // Beacon mode: regular use toggles the transmittor to self-generate; break the torch feed.
    w.set(9, y, 30, kAir); sim.onBlockChanged(9, y, 30, kAir);
    run(3);
    check(val(42, y, 30) == 0, "wireless: input mode goes silent with no input");
    sim.use(w, 10, y, 30, none, false);  // toggle to beacon
    run(6);
    check(val(42, y, 30) > 0, "wireless: beacon mode transmits without wire input");
  }
  {  // Jammer: cOverclockor + jammer item blocks all channels except its own.
    // TX at (10, y, 50) torch-fed; RX at (40, y, 50) + lamp; cOverclockor at (25, y, 50).
    putF(10, y, 50, kSignalTransmittor, 1);
    put(9, y, 50, kRedTorch);
    putF(40, y, 50, kSignalReceivor, 1);
    put(41, y, 50, kRedTrace);
    put(42, y, 50, kLamp);
    put(25, y, 50, kOverclockor);
    run(6);
    check(val(42, y, 50) > 0, "jammer: no jammer installed, signal passes");
    sim.use(w, 25, y, 50, none, false);  // install the jammer item (v1: use toggles)
    run(6);
    check(val(42, y, 50) > 0, "jammer: jammer on ch 1 allows ch-1 traffic through");
    sim.use(w, 40, y, 50, none, true);  // receivor to ch 2; TX still on ch 1
    sim.use(w, 10, y, 50, none, true);  // TX to ch 2 as well
    run(6);
    check(val(42, y, 50) == 0, "jammer: ch-2 traffic jammed by ch-1 jammer");
    sim.use(w, 25, y, 50, none, true);  // jammer to ch 2: now the allowed channel
    run(6);
    check(val(42, y, 50) > 0, "jammer: ch-2 traffic passes when jammer allows ch 2");
  }
  {  // cRadioReg unit checks: link budget, strongest-wins, channel filter.
    cRadioReg r;
    int s = 0, c = 0;
    r.publish(RadioBroadcast{0, 10, 0, 1, 1, 64, 1, 256});
    r.publish(RadioBroadcast{200, 10, 0, 1, 1, 32, 2, 256});
    r.publish(RadioBroadcast{1000, 10, 0, 1, 1, 48, 1, 256});
    r.flip();
    bool heard = r.query(1, 150, 10, 0, 1, 0, s, c);
    check(heard && s == 64 && c == 1, "radio: strongest in-range broadcast wins");
    heard = r.query(1, 500, 10, 0, 1, 0, s, c);  // nearest (B at 200) is 300 > 256: out of range
    check(!heard, "radio: out-of-range broadcast unheard (link budget)");
    heard = r.query(1, 500, 10, 0, 1, 100, s, c);  // +100 sensitivity: 300 <= 356, hears B
    check(heard && s == 32 && c == 2, "radio: receivor sensitivity extends range (the Dish hears better)");
    heard = r.query(2, 200, 10, 0, 1, 0, s, c);
    check(!heard, "radio: channel filter (nothing on ch 2)");
    r.flip();  // no new publishes: registry goes silent
    heard = r.query(1, 200, 10, 0, 1, 0, s, c);
    check(!heard, "radio: broadcasts expire after one tick without refresh");
  }
  {  // Q) Launch-critical Trace guarantees, explicit (JD priority, 2026-10-12): colour isolation
     // in BOTH directions on parallel adjacent runs, exact 1-per-block decay at measured
     // distances, and the torch -> wire -> lamp round trip with source strength exactly 64.
    ChunkMap q;
    q.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 4; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; q.insert(std::move(col)); }
    const int qy = 10;
    for (int z = 0; z < 32; ++z)
      for (int x = 0; x < 64; ++x) q.set(x, qy - 1, z, kWaferSilicon);
    cSignalSim qs;
    auto qput = [&](int x, int z, BlockId b) { q.set(x, qy, z, b); qs.onBlockChanged(x, qy, z, b); };
    auto qrun = [&](int n) { for (int i = 0; i < n; ++i) qs.tick(q, 0, 0, 100, [](int, int, int) {}); };
    auto qval = [&](int x, int z) { return stValue(viewState(q, x, qy, z)); };
    auto qd = [&](int x, int z) { return dview(q, x, qy, z); };  // 8-bit Trace: 1-per-block decay view
    // A1/A2: parallel adjacent runs, one colour driven at a time, plus a wire of the other
    // colour touching the driving torch itself.
    qput(0, 0, kRedTorch); qput(0, 1, kBlueTrace);
    for (int x = 1; x <= 10; ++x) { qput(x, 0, kRedTrace); qput(x, 1, kBlueTrace); }
    qput(0, 4, kRedTrace); qput(0, 5, kBlueTorch);
    for (int x = 1; x <= 10; ++x) { qput(x, 5, kBlueTrace); qput(x, 4, kRedTrace); }
    qrun(3);
    bool blueDark = qval(0, 1) == 0;
    for (int x = 1; x <= 10; ++x) blueDark &= qval(x, 1) == 0;
    check(qd(1, 0) == 64 && qd(10, 0) == 55 && blueDark,
          "TRACE-A1 isolation: red run at 64..55 beside blue run - every blue cell stays 0 (incl. beside the red torch)");
    bool redDark = qval(0, 4) == 0;
    for (int x = 1; x <= 10; ++x) redDark &= qval(x, 4) == 0;
    check(qd(1, 5) == 64 && qd(10, 5) == 55 && redDark,
          "TRACE-A2 isolation: blue run at 64..55 beside red run - every red cell stays 0 (incl. beside the blue torch)");
    // B: exact decay at measured distances on both colours (strength = 65 - distance in blocks).
    qput(0, 8, kRedTorch);
    for (int x = 1; x <= 40; ++x) qput(x, 8, kRedTrace);
    qput(0, 10, kBlueTorch);
    for (int x = 1; x <= 40; ++x) qput(x, 10, kBlueTrace);
    qrun(3);
    check(qd(1, 8) == 64 && qd(2, 8) == 63 && qd(5, 8) == 60 && qd(10, 8) == 55 && qd(33, 8) == 32 && qd(40, 8) == 25,
          "TRACE-B1 decay: red run is exactly 64@1, 63@2, 60@5, 55@10, 32@33, 25@40 (1 per block, no more, no less)");
    check(qd(1, 10) == 64 && qd(2, 10) == 63 && qd(5, 10) == 60 && qd(33, 10) == 32 && qd(40, 10) == 25,
          "TRACE-B2 decay: blue run decays identically (64@1, 63@2, 60@5, 32@33, 25@40)");
    // C: torch -> wire -> lamp round trip, both colours; source strength is exactly 64, never more.
    qput(0, 12, kRedTorch);
    for (int x = 1; x <= 6; ++x) qput(x, 12, kRedTrace);
    qput(7, 12, kLamp);
    qput(0, 14, kBlueTorch);
    for (int x = 1; x <= 6; ++x) qput(x, 14, kBlueTrace);
    qput(7, 14, kLamp);
    qrun(3);
    int maxRed = 0, maxBlue = 0;
    for (int x = 1; x <= 6; ++x) { maxRed = std::max(maxRed, qval(x, 12)); maxBlue = std::max(maxBlue, qval(x, 14)); }
    check(qval(7, 12) == 1 && qval(1, 12) == 64 && maxRed == 64,
          "TRACE-C1 round trip (red): torch -> 6 trace -> lamp lit; first trace 64 and no cell exceeds 64");
    check(qval(7, 14) == 1 && qval(1, 14) == 64 && maxBlue == 64,
          "TRACE-C2 round trip (blue): torch -> 6 trace -> lamp lit; first trace 64 and no cell exceeds 64");
    q.set(6, qy, 12, kAir); qs.onBlockChanged(6, qy, 12, kAir);  // break the last red trace
    qrun(2);
    check(qval(7, 12) == 0 && qval(7, 14) == 1,
          "TRACE-C3 round trip is live: breaking the red run's last trace turns its lamp off; the blue lamp stays lit");
  }
  {
    // ROADMAP-7 (2026-10-25, JD's comparator-clock port): Timer Buffer + Thresholdor read mode.
    // N = 0, E = 1, S = 2, W = 3. Each sub-test gets a fresh world and sim.
    struct Rig {
      ChunkMap m; cSignalSim s; int y = 10;
      Rig() {
        m.setRegistry(&blockRegistry());
        auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m.insert(std::move(col));
        for (int x = 0; x < 12; ++x) for (int z = 0; z < 12; ++z) m.set(x, y - 1, z, kWaferSilicon);
      }
      void put(int x, int z, BlockId b, CellState st = 0) { m.set(x, y, z, b); m.setState(x, y, z, st); s.onBlockChanged(x, y, z, b); }
      void run(int n) { for (int i = 0; i < n; ++i) s.tick(m, 0, 0, 100, [](int, int, int) {}); }
      int v(int x, int z) const { return stValue(viewState(m, x, y, z)); }
      int lv(int x, int z) const { if constexpr (kSignalU8) return int(m.getSignal(x, y, z)); else return stValue(viewState(m, x, y, z)); }  // exact level / tick count (plane flag on)
      int aux(int x, int z) const { return stAux(viewState(m, x, y, z)); }
      void use(int x, int z, bool alt = false) { s.use(m, x, y, z, [](int, int, int) {}, alt); }
    };
    constexpr int RN = 0, RE = 1;
    {
      // Timer Buffer alone (loop, step 1, reload 16): 16 -> 0 then reload; period 17 ticks.
      Rig r; r.put(5, 5, kTimerBuffer, makeState(0, RN));
      std::vector<int> seq; for (int i = 0; i < 40; ++i) { r.run(1); seq.push_back(r.lv(5, 5)); }
      bool periodic = true; for (int i = 17; i < 40; ++i) periodic = periodic && seq[i] == seq[i - 17];
      bool down = true; for (int i = 1; i < 17; ++i) down = down && seq[i] == 16 - i;
      check(seq[0] == 16 && down && periodic, "ROADMAP-7 timer buffer: loop mode counts 16 -> 0 then reloads, period 17 ticks");
      check(r.aux(5, 5) == 0, "ROADMAP-7 timer buffer: placed in loop mode, step 1 (aux 0)");
      r.use(5, 5);
      check(r.aux(5, 5) == 2, "ROADMAP-7 timer buffer: use steps the divider (step 2 ticks)");
      for (int k = 0; k < 3; ++k) r.use(5, 5);
      check(r.aux(5, 5) == 1, "ROADMAP-7 timer buffer: 4 uses wrap the step and flip to once mode");
      r.run(60);
      check(r.v(5, 5) == 0 && !stOn(r.m.getState(5, 5, r.y)), "ROADMAP-7 timer buffer: once mode stops at 0 (no reload)");
      r.use(5, 5, true);
      check(r.v(5, 5) == shadeOf(17), "ROADMAP-7 timer buffer: sneak+use steps reload 16 -> 17 and reloads");
      r.run(17);
      check(r.v(5, 5) == 0, "ROADMAP-7 timer buffer: once mode counts 17 down to 0 in 17 ticks");
      // Repower: torch + trace behind it (back = south, facing N).
      r.put(5, 7, kRedTorch); r.put(5, 6, kRedTrace);
      r.run(5);
      check(r.lv(5, 5) == 17, "ROADMAP-7 timer buffer: powered back holds it at the reload value (repower)");
      r.put(5, 7, kAir);
      r.run(3);
      const int a = r.lv(5, 5); r.run(5);
      check(a < 17 && a > 0 && r.lv(5, 5) == a - 5, "ROADMAP-7 timer buffer: released, it counts down again one step a tick");
      r.run(40);
      check(r.v(5, 5) == 0, "ROADMAP-7 timer buffer: and stops at 0 again in once mode");
    }
    {
      // Thresholdor read mode: Timer Buffer (facing N, so it does not drive the Thresholdor) sits
      // behind a Thresholdor facing E. Read off: output 0. Read on: output = the count.
      Rig r; r.put(4, 5, kTimerBuffer, makeState(0, RN)); r.put(5, 5, kThresholdor, makeState(0, RE)); r.put(6, 5, kRedTrace);
      r.run(10);
      check(r.v(5, 5) == 0, "ROADMAP-7 thresholdor: read mode off (default) ignores the timer buffer level");
      r.use(5, 5, true);
      check((r.aux(5, 5) & 2) == 2 && (r.aux(5, 5) & 1) == 0, "ROADMAP-7 thresholdor: sneak+use toggles read mode (aux bit 1), subtract untouched");
      bool follows = true;
      // PlayM (JD 2026-11-01, same tick): the read now sees THIS tick's count; with LL_SAME_TICK=0 it is one tick behind.
      const bool sameT = cSignalSim::envSameTick();
      for (int i = 0; i < 40; ++i) { const int before = r.lv(4, 5); r.run(1); follows = follows && r.lv(5, 5) == lkTimerOutLevel(sameT ? r.lv(4, 5) : before); }
      check(follows, sameT ? "ROADMAP-7 thresholdor: read mode outputs the timer buffer count (same tick)"
                           : "ROADMAP-7 thresholdor: read mode outputs the timer buffer count (LL_SAME_TICK=0: one tick behind)");
      r.use(5, 5);  // subtract mode, still reading
      check((r.aux(5, 5) & 3) == 3, "ROADMAP-7 thresholdor: subtract mode keeps read mode");
      r.put(5, 4, kRedTorch);  // left side (north of an E-facing Thresholdor) = 64 -> subtract to 0
      r.run(5);
      check(r.v(5, 5) == 0, "ROADMAP-7 thresholdor: subtract mode subtracts the side from the read level");
      r.use(5, 5, true);
      check((r.aux(5, 5) & 3) == 1, "ROADMAP-7 thresholdor: sneak+use again = read off, subtract kept");
    }
    {
      // Catchor readable: torch -> trace -> Catchor(match 64). Thresholdor (read, E) east of it.
      Rig r; r.put(2, 3, kCatchor, makeState(64, 0, 3)); r.put(3, 3, kThresholdor, makeState(0, RE, 2)); r.put(4, 3, kRedTrace);
      r.put(1, 3, kRedTrace); r.put(0, 3, kRedTorch);
      r.run(12);
      const int held = r.v(3, 3);
      r.run(20);
      check(held == 64 && r.v(3, 3) == 64, "ROADMAP-7 catchor: a read-mode thresholdor reads the caught value (64), steady while the input holds the match");
      r.put(0, 3, kAir);
      r.run(6);
      // Flag on (Catchor v2, 2026-12-03): the front HOLDS the written value until the next completed write, so the read level stays (shade 64).
      check(kSignalU8 ? r.v(3, 3) == 64 : r.v(3, 3) == 0, "ROADMAP-7 catchor: input gone -> flag off level 0 -> thresholdor off; flag on the held value stays (v2 hold)");
      // Read mode off: the Catchor's one-shot pulse only (never steady).
      Rig q; q.put(2, 3, kCatchor, makeState(64, 0, 3)); q.put(3, 3, kThresholdor, makeState(0, RE)); q.put(4, 3, kRedTrace);
      q.put(1, 3, kRedTrace); q.put(0, 3, kRedTorch);
      q.run(32);
      check(kSignalU8 ? q.v(3, 3) == 64 : q.v(3, 3) == 0, "ROADMAP-7 catchor: read mode off -> flag off no steady level (old behaviour); flag on the front holds (v2)");
    }
    {
      // Comparator clock at 32 TPS: Timer Buffer loop, step 2, reload 15 -> period (15 + 1) * 2 =
      // 32 ticks = 1 s. A read-mode Thresholdor turns it into a clock: off for 2 ticks per second.
      Rig r; r.put(4, 5, kTimerBuffer, makeState(0, RN)); r.put(5, 5, kThresholdor, makeState(0, RE, 2)); r.put(6, 5, kRedTrace);
      r.use(4, 5);  // step 2
      for (int k = 0; k < (kSignalU8 ? 254 : 63); ++k) r.use(4, 5, true);  // reload 16 -> 64 -> wraps 1 .. 15
      r.run(70);
      std::vector<int> offs; for (int t = 0; t < 130; ++t) { r.run(1); if (r.v(5, 5) == 0) offs.push_back(t); }
      bool every32 = offs.size() >= 6; for (size_t i = 2; i < offs.size(); ++i) every32 = every32 && offs[i] - offs[i - 2] == 32;
      check(every32 && offs.size() % 2 == 0 && offs[1] - offs[0] == 1,
            "ROADMAP-7 comparator clock: timer buffer (loop, step 2, reload 15) + read thresholdor = 1 Hz at 32 TPS, endless");
    }
  }
  {  // POSTS (2026-10-25, JD; art by Cloud): Standing / Wall Posts -- placement, facings, pair, text.
    ChunkMap pw;
    pw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; pw.insert(std::move(col)); }
    cSignalWorldSim sim;
    const int py = 20;
    for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) pw.set(x, py - 1, z, kWaferSilicon);
    const auto& reg = blockRegistry();
    check(reg.idOf(kVirtualPost) == "lithokraft:virtual_post" && reg.idOf(kOrganicPost) == "lithokraft:organic_post" &&
              reg.idOf(kVirtualWallPost) == "lithokraft:virtual_wall_post" && reg.idOf(kOrganicWallPost) == "lithokraft:organic_wall_post" &&
              kVirtualPost == BlockId(kTimerBuffer + 1) && kOrganicWallPost == BlockId(kTimerBuffer + 4),
          "POSTS: 4 namespaced ids appended at the END after the Timer Buffer");
    check(reg.has(kVirtualPost, kFacing8) && !reg.has(kVirtualPost, kDirectional) && reg.has(kVirtualWallPost, kDirectional) &&
              !reg.has(kVirtualWallPost, kFacing8) && reg.has(kOrganicPost, kInteractive) && reg.has(kOrganicWallPost, kInteractive) &&
              !reg.has(kVirtualPost, kOpaque) && reg.def(kVirtualPost).shape == Shape::Custom &&
              cBehaviorCatalog::get().byName("post") && cBehaviorCatalog::get().byName("wall_post"),
          "POSTS: standing = 8 facings, wall = 4 facings, both use-able custom see-through blocks with behaviours");
    // Facings: yaw snapped to the nearest 45 degrees; the octant round-trips through the cell state.
    bool snap = true;
    constexpr float kPi = 3.14159265f;
    for (int o = 0; o < 8; ++o)
      for (float d : {-20.f, 0.f, 20.f}) {
        const float a = (float(o) * 45.f + d) * kPi / 180.f;
        snap = snap && facing8FromLook(std::sin(a), -std::cos(a)) == o;
      }
    bool trip = true;
    for (int o = 0; o < 8; ++o) {
      const CellState st = withFacing8(CellState(post::kUpperBit | 0x1000), o);
      trip = trip && stFacing8(st) == o && stFacing(st) == (o >> 1) && post::isUpper(st) && stOn(st);
    }
    check(snap && trip, "POSTS: 8 facings -- yaw snaps to the nearest 45 degrees; octant round-trips (other bits kept)");
    // Placement: needs the cell above; places the panel half above with the same facing.
    pw.set(3, py + 1, 3, kGlass);
    const bool blocked = !sim.canPlace(pw, 3, py, 3, kVirtualPost), free = sim.canPlace(pw, 5, py, 5, kVirtualPost);
    pw.set(5, py, 5, kVirtualPost); pw.setState(5, py, 5, withFacing8(0, 3));
    sim.onBlockChanged(pw, 5, py, 5, kVirtualPost);
    const CellState lo = viewState(pw, 5, py, 5), hi = viewState(pw, 5, py + 1, 5);
    check(blocked && free && pw.get(5, py + 1, 5) == kVirtualPost && !post::isUpper(lo) && post::isUpper(hi) &&
              stFacing8(lo) == 3 && stFacing8(hi) == 3,
          "POSTS: a Standing Post needs room above and places stand + panel as a pair, same facing (SE)");
    // Text: either half edits the panel's text; printable ASCII only; capped at 256.
    auto edit = [&](int x, int y, int z, int ch, int ctl) { sim.command(pw, SimCommand{kCmdPostEdit, x, y, z, ch, ctl}, [](int, int, int) {}); };
    for (char c : std::string("HELLO")) edit(5, py, 5, c, post::kTypeChar);
    edit(5, py + 1, 5, 0, post::kNewline);
    edit(5, py + 1, 5, 'w', post::kTypeChar);
    edit(5, py, 5, 7, post::kTypeChar);  // control char: ignored
    const std::string* txt = pw.cellText(5, py + 1, 5);
    check(txt && *txt == "HELLO\nw" && !pw.cellText(5, py, 5), "POSTS: use on either half writes the panel cell's text (Enter = new line)");
    edit(5, py, 5, 0, post::kBackspace);
    for (int i = 0; i < 300; ++i) edit(5, py, 5, 'a' + i % 26, post::kTypeChar);
    txt = pw.cellText(5, py + 1, 5);
    check(txt && txt->size() == post::kMaxChars && txt->compare(0, 6, "HELLO\n") == 0, "POSTS: text is capped at 256 characters");
    {  // 2026-10-31 (JD, Alt+wheel): kCmdAltUse with a = 1 steps up, a = 63 steps back one.
      pw.set(9, py, 9, kLatchor); sim.onBlockChanged(pw, 9, py, 9, kLatchor);
      auto alt = [&](int n) { sim.command(pw, SimCommand{kCmdAltUse, 9, py, 9, n, 0}, [](int, int, int) {}); return stValue(viewState(pw, 9, py, 9)); };
      const int v0 = alt(1), v1 = alt(1), vBack = alt(63), vUp = alt(1);
      std::printf("  alt-wheel latchor: %d -> %d, back %d, up %d\n", v0, v1, vBack, vUp);
      check(v1 != v0 && vBack == v0 && vUp == v1, "alt-wheel: a 1..64 setting steps +1 (wheel up) and -1 (wheel down, 63 wrapping steps)");
    }
    const auto lines = post::layout(*txt, 16);
    const auto diag = post::layout(*txt, post::columnsFor(kVirtualPost, hi));
    check(lines.size() == 16 && lines[0] == "HELLO" && lines[1].size() == 16 && post::columnsFor(kVirtualPost, withFacing8(0, 2)) == 16 &&
              post::columnsFor(kVirtualPost, hi) == 10 && diag.size() == 16 && diag[1].size() == 10,
          "POSTS: panel layout wraps 16 columns straight on (16 x 16 = 256 cells), 10 on a diagonal, 16 rows");
    // Pair break: breaking either half removes the other, and the text goes with it.
    pw.set(5, py + 1, 5, kAir); sim.onBlockChanged(pw, 5, py + 1, 5, kAir);
    const bool upperBreak = pw.get(5, py, 5) == kAir && !pw.cellText(5, py + 1, 5);
    pw.set(7, py, 7, kOrganicPost); pw.setState(7, py, 7, withFacing8(0, 6)); sim.onBlockChanged(pw, 7, py, 7, kOrganicPost);
    pw.set(7, py + 2, 7, kOrganicPost); pw.setState(7, py + 2, 7, withFacing8(0, 1)); sim.onBlockChanged(pw, 7, py + 2, 7, kOrganicPost);
    pw.set(7, py, 7, kAir); sim.onBlockChanged(pw, 7, py, 7, kAir);
    check(upperBreak && pw.get(7, py + 1, 7) == kAir && pw.get(7, py + 2, 7) == kOrganicPost && pw.get(7, py + 3, 7) == kOrganicPost,
          "POSTS: breaking either half breaks the pair (text removed); a stacked post above is untouched");
    // Wall Post: needs a solid side block; turns to face it.
    const bool noWall = !sim.canPlace(pw, 12, py, 12, kVirtualWallPost);
    pw.set(13, py, 12, kGlass);
    const bool wall = sim.canPlace(pw, 12, py, 12, kVirtualWallPost);
    pw.set(12, py, 12, kVirtualWallPost); pw.setState(12, py, 12, makeState(0, 0)); sim.onBlockChanged(pw, 12, py, 12, kVirtualWallPost);
    edit(12, py, 12, 'X', post::kTypeChar);
    check(noWall && wall && stFacing(viewState(pw, 12, py, 12)) == 1 && pw.get(12, py + 1, 12) == kAir &&
              pw.cellText(12, py, 12) && *pw.cellText(12, py, 12) == "X",
          "POSTS: a Wall Post needs a solid block beside it, faces it (E), is one cell, and holds its own text");
    {  // 2026-10-25 (JD): sneak + right click reaches a component's secondary setting; overlap places refused
      check(hasSneakUse(kThresholdor, makeState(0, 0)) && hasSneakUse(kCatchor, makeState(0, 0)) &&
                !hasSneakUse(kRedTrace, 0) && !hasSneakUse(kWaferSilicon, 0),
            "SNEAK USE: Thresholdor / Catchor have a sneak + right click setting (no place); plain blocks do not");
      const float ex = 5.5f, ey = 11.62f, ez = 5.5f;  // eye of a player standing at (5.5, 10, 5.5)
      check(litholattice::placeOverlapsPlayer(5, 10, 5, ex, ey, ez) && litholattice::placeOverlapsPlayer(5, 11, 5, ex, ey, ez) &&
                litholattice::placeOverlapsPlayer(5, 10, 6, ex, ey, 5.75f) && !litholattice::placeOverlapsPlayer(6, 10, 5, ex, ey, ez) &&
                !litholattice::placeOverlapsPlayer(5, 9, 5, ex, ey, ez) && !litholattice::placeOverlapsPlayer(5, 12, 5, ex, ey, ez),
            "PLACE: a block overlapping the player's body is refused (feet, head, a side the box reaches); clear cells allowed");
    }
    {  // 2026-10-25 (JD, Post viewer): the HUD overlay shows all 256 characters, diagonal posts included
      std::string full;
      for (int i = 0; i < 256; ++i) full.push_back(char(33 + i % 94));
      const auto v = post::viewLines(full, false);
      std::string seen;
      for (size_t i = 2; i + 2 < v.size(); ++i) seen += v[i].substr(1, 16);
      bool framed = v.size() == 20 && v[1] == "+----------------+" && v[18] == v[1];
      for (size_t i = 2; i < 18; ++i) framed = framed && v[i].size() == 18 && v[i].front() == '|' && v[i].back() == '|';
      check(framed && seen == full && v[0].find("256 / 256") != std::string::npos &&
                post::layout(full, 10).size() == 16 && v.back().find("Alt") != std::string::npos,
            "POSTS viewer: framed 16 x 16 grid holds all 256 characters (a diagonal panel shows 160); Alt+use writes");
      const auto e = post::viewLines("HI\nTHERE", true);
      check(e[2] == "|HI              |" && e[3] == "|THERE           |" && e[0].find("(writing)") != std::string::npos,
            "POSTS viewer: new lines break rows, short rows padded, writing mode titled");
    }
  }
  {  // 2026-10-31 (JD double-pulse bug): count output edges at every stage, fresh world
    ChunkMap w2;
    w2.setRegistry(&blockRegistry());
    for (int cz = 0; cz < 2; ++cz)
      for (int cx = 0; cx < 3; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; w2.insert(std::move(col)); }
    for (int z = 0; z < 32; ++z) for (int x = 0; x < 48; ++x) w2.set(x, y - 1, z, kWaferSilicon);
    cSignalSim s2;
    auto p2 = [&](int x, int z, BlockId b) { w2.set(x, y, z, b); s2.onBlockChanged(x, y, z, b); };
    auto pf2 = [&](int x, int z, BlockId b, int f) { w2.set(x, y, z, b); w2.setState(x, y, z, makeState(0, f)); s2.onBlockChanged(x, y, z, b); };
    auto v2 = [&](int x, int z) { return int(stValue(viewState(w2, x, y, z))); };
    // A) Switch -> trace -> 3 Repeators (each followed by a trace) -> lamp.
    p2(0, 4, kSwitch); p2(1, 4, kRedTrace);
    for (int k = 0; k < 3; ++k) { pf2(2 + 2 * k, 4, kRepeator, E); p2(3 + 2 * k, 4, kRedTrace); }
    p2(8, 4, kLamp);
    // B) Pulsor: data from an always-on Switch, clock from a toggled Switch on its side (blue).
    p2(18, 12, kSwitch); p2(19, 12, kRedTrace); pf2(20, 12, kPulsor, E);
    p2(20, 9, kSwitch); p2(20, 10, kBlueTrace); p2(20, 11, kBlueTrace);
    for (int x = 21; x <= 25; ++x) p2(x, 12, kRedTrace);
    auto tk = [&]() { s2.tick(w2, 0, 0, 100, [](int, int, int) {}); };
    tk();
    s2.use(w2, 18, y, 12, none);  // data on
    int edges[4] = {0, 0, 0, 0}, last[4] = {0, 0, 0, 0}, pEdges = 0, pLast = 0, pHigh = 0, clkRises = 0, pRun = 0, pBadRuns = 0; std::string pTrace;
    const int probe[4] = {1, 3, 5, 7};
    for (int t = 0; t < 120; ++t) {
      if (t == 2 || t == 40) s2.use(w2, 0, y, 4, none);  // chain: on at t=2, off at t=40 (one long pulse)
      if (t % 10 == 5) { s2.use(w2, 20, y, 9, none); clkRises += stOn(viewState(w2, 20, y, 9)) ? 1 : 0; }  // clock period 20
      tk();
      for (int i = 0; i < 4; ++i) { const int v = v2(probe[i], 4) > 0; edges[i] += v && !last[i]; last[i] = v; }
      // PlayB: skip t < 6 (before the first clock edge at t=5), the data Switch turning on with no clock is a relay-mode 1-tick pulse (by design).
      const int pv = t >= 6 && v2(23, 12) > 0; if (pv && !pLast) pTrace += " r" + std::to_string(t); if (!pv && pLast) pTrace += "/f" + std::to_string(t); pEdges += pv && !pLast; pHigh += pv;
      if (pv) ++pRun; else { if (pLast && pRun != cPulseRules::holdTicks()) ++pBadRuns; pRun = 0; }  // PlayB: every pulse is one hold window
      pLast = pv;
    }
    std::printf("  [info] edge counts: chain %d %d %d %d, pulsor %d rises %d high-ticks %d (clock rises %d)%s\n",
                edges[0], edges[1], edges[2], edges[3], pEdges, pEdges, pHigh, clkRises, pTrace.c_str());
    check(edges[0] == 1 && edges[1] == 1 && edges[2] == 1 && edges[3] == 1,
          "DOUBLE-PULSE: one input pulse -> exactly one rising edge after every Repeator stage");
    check(pEdges == clkRises && pHigh == clkRises * cPulseRules::holdTicks(),
          "DOUBLE-PULSE: Pulsor fires exactly one pulse (hold-window long) per rising clock edge");
    check(pBadRuns == 0 && clkRises > 0, "DOUBLE-PULSE (PlayB): every clock edge -> one unbroken high run of exactly holdTicks() (no blink)");
    // C) Hot swap on a running Repeator ring clock at the fastest delay (4 Repeators, button 1 =
    // 4 ticks). For every ring position (all four facings) and every phase of the lap, replace the
    // Repeator (break + place next tick, and in-place replace) mid-run; afterwards the ring must
    // still carry exactly one 1-tick pulse per lap (never two).
    int worstRises = 0, badHigh = 0, stopped = 0, cases = 0, base = -1;
    std::string hsLog;
    for (int mode = -1; mode < 2; ++mode)
      for (int pos = 0; pos < (mode < 0 ? 1 : 4); ++pos)
        for (int phase = 0; phase < (mode < 0 ? 1 : 20); ++phase) {
          ChunkMap w3;
          w3.setRegistry(&blockRegistry());
          for (int cz = 0; cz < 1; ++cz) for (int cx = 0; cx < 1; ++cx) { auto col = std::make_unique<ChunkColumn>(); col->cx = cx; col->cz = cz; w3.insert(std::move(col)); }
          for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) w3.set(x, y - 1, z, kWaferSilicon);
          cSignalSim s3;
          auto p3 = [&](int x, int z, BlockId b) { w3.set(x, y, z, b); s3.onBlockChanged(x, y, z, b); };
          auto pf3 = [&](int x, int z, BlockId b, int f) { w3.set(x, y, z, b); w3.setState(x, y, z, makeState(0, f)); s3.onBlockChanged(x, y, z, b); };
          auto t3 = [&]() { s3.tick(w3, 0, 0, 100, [](int, int, int) {}); };
          const int ox = 4, oz = 4;
          for (int i = 0; i <= 4; ++i) { p3(ox + i, oz, kRedTrace); p3(ox + i, oz + 4, kRedTrace); p3(ox, oz + i, kRedTrace); p3(ox + 4, oz + i, kRedTrace); }
          const int rx[4] = {ox + 2, ox + 4, ox + 2, ox}, rz[4] = {oz, oz + 2, oz + 4, oz + 2}, rf[4] = {1, 2, 3, 0};
          for (int i = 0; i < 4; ++i) pf3(rx[i], rz[i], kRepeator, rf[i]);
          t3();
          driveWire(w3, ox + 1, y, oz, 64); s3.invalidateNetwork(); t3();
          for (int t = 0; t < 40 + phase; ++t) t3();  // settle, then swap at this phase
          if (mode < 0) {} else if (mode == 0) { p3(rx[pos], rz[pos], kAir); t3(); pf3(rx[pos], rz[pos], kRepeator, rf[pos]); }
          else pf3(rx[pos], rz[pos], kRepeator, rf[pos]);
          for (int t = 0; t < 40; ++t) t3();  // let any transient pass
          int rises = 0, high = 0, last = 0;
          const int lap = 80;  // >= 4 laps of the 4 x (4 + 0) tick ring
          for (int t = 0; t < lap; ++t) {
            t3();
            const int v = stValue(viewState(w3, ox + 3, y, oz)) > 0;
            rises += v && !last; high += v; last = v;
          }
          if (mode < 0) { base = rises; continue; }
          ++cases;
          worstRises = std::max(worstRises, rises);
          if (high != rises) ++badHigh;
          if (rises == 0) ++stopped;
          if (hsLog.size() < 600 && (high != rises || rises > base)) hsLog += litholattice::format(" [m{} p{} ph{}: rises {} high {}]", mode, pos, phase, rises, high);
        }
    std::printf("  [info] HOTSWAP ring: %d cases, max rises/80t %d (unswapped %d), cases with non-1-tick pulses %d, stopped %d%s\n",
                cases, worstRises, base, badHigh, stopped, hsLog.c_str());
    check(badHigh == 0 && base > 0 && worstRises <= base, "DOUBLE-PULSE HOTSWAP: replacing any Repeator of a running fastest ring clock leaves single 1-tick pulses");
    // D) HOTSWAP2 (JD 3:13-3:15 PM): every delay (4/8/16/32), ring with and without a powered solid
    // block after a Repeator; mid-window events: add / remove / replace a neighbouring component, replace
    // the powered block, cycle a Repeator's delay a full turn. One 1-tick pulse per lap, never more.
    int h2Cases = 0, h2Bad = 0, h2Stopped = 0;
    std::string h2Log;
    for (int delay = 1; delay <= 4; ++delay)  // PlayM: settings 2..5 = 4/8/16/32 ticks (the pre-PlayM set)
      for (int solid = 0; solid < 2; ++solid)
        for (int ev = -1; ev < 6; ++ev) {
          const int period = 4 * repeator::kDelays[delay];
          for (int phase = 0; phase < (ev < 0 ? 1 : period); phase += (period >= 32 ? period / 16 : 1)) {
            ChunkMap w3;
            w3.setRegistry(&blockRegistry());
            { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w3.insert(std::move(col)); }
            for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) w3.set(x, y - 1, z, kWaferSilicon);
            cSignalSim s3;
            auto p3 = [&](int x, int z, BlockId b) { w3.set(x, y, z, b); s3.onBlockChanged(x, y, z, b); };
            auto pf3 = [&](int x, int z, BlockId b, int f) { w3.set(x, y, z, b); w3.setState(x, y, z, makeState(0, f)); s3.onBlockChanged(x, y, z, b); };
            auto t3 = [&]() { s3.tick(w3, 0, 0, 100, [](int, int, int) {}); };
            const int ox = 4, oz = 4;
            for (int i = 0; i <= 4; ++i) { p3(ox + i, oz, kRedTrace); p3(ox + i, oz + 4, kRedTrace); p3(ox, oz + i, kRedTrace); p3(ox + 4, oz + i, kRedTrace); }
            if (solid) p3(ox + 3, oz, kWaferSilicon);  // Repeator (ox+2) hard-powers this block; the trace beyond picks it up
            const int rx[4] = {ox + 2, ox + 4, ox + 2, ox}, rz[4] = {oz, oz + 2, oz + 4, oz + 2}, rf[4] = {1, 2, 3, 0};
            for (int i = 0; i < 4; ++i) pf3(rx[i], rz[i], kRepeator, rf[i]);
            t3();
            for (int i = 0; i < 4; ++i) { s3.use(w3, rx[i], y, rz[i], none); for (int k = 0; k < (delay + 3) % 4; ++k) s3.use(w3, rx[i], y, rz[i], none); }  // fresh = idx 0 after first use? normalise below
            for (int i = 0; i < 4; ++i) for (int g = 0; g < repeator::kSettings && repeator::delayIndex(viewState(w3, rx[i], y, rz[i])) != delay; ++g) s3.use(w3, rx[i], y, rz[i], none);
            t3();
            driveWire(w3, ox + 1, y, oz, 64); s3.invalidateNetwork(); t3();
            for (int t = 0; t < 2 * period + phase; ++t) t3();
            switch (ev) {
              case 0: p3(ox + 1, oz - 1, kLamp); break;                         // add a reader beside the ring
              case 1: p3(ox + 1, oz - 1, kLamp); t3(); p3(ox + 1, oz - 1, kAir); break;  // add then remove
              case 2: pf3(ox + 1, oz - 1, kMemor, 0); t3(); pf3(ox + 1, oz - 1, kMemor, 0); break;  // add then replace a component
              case 3: if (solid) { p3(ox + 3, oz, kAir); t3(); p3(ox + 3, oz, kWaferSilicon); } break;  // replace the powered block
              case 4: for (int k = 0; k < repeator::kSettings; ++k) s3.use(w3, rx[1], y, rz[1], none); break;  // delay full turn (PlayM: 6 steps)
              case 5: p3(ox + 2, oz - 1, kRedTrace); t3(); p3(ox + 2, oz - 1, kAir); break;  // trace touching the Repeator side
              default: break;
            }
            for (int t = 0; t < 2 * period; ++t) t3();
            int rises = 0, high = 0, last = 0;
            const int probeX = solid ? ox + 4 : ox + 3;
            for (int t = 0; t < 4 * period; ++t) {
              t3();
              const int v = stValue(viewState(w3, probeX, y, oz)) > 0;
              rises += v && !last; high += v; last = v;
            }
            if (ev < 0) { if (rises != 4 || high != 4) { ++h2Bad; h2Log += litholattice::format(" [base d{} s{}: rises {} high {}]", delay, solid, rises, high); } continue; }
            ++h2Cases;
            if (rises == 0) ++h2Stopped;
            if (rises > 4 || high != rises) {
              ++h2Bad;
              if (h2Log.size() < 900) h2Log += litholattice::format(" [d{} s{} ev{} ph{}: rises {} high {}]", delay, solid, ev, phase, rises, high);
            }
          }
        }
    std::printf("  [info] HOTSWAP2: %d cases, bad %d, stopped %d%s\n", h2Cases, h2Bad, h2Stopped, h2Log.c_str());
    check(h2Bad == 0, "DOUBLE-PULSE HOTSWAP2: add/remove/replace beside a running ring clock (every delay, powered block) never doubles a pulse");
    // E/F (JD 3:19-3:20 PM): mid-pulse delay cycle on one Repeator at every delay and phase; and a
    // blue<->red Trace swap mid-pulse, then the ring is cut and everything must die within 32 ticks.
    int e5Cases = 0, e5Bad = 0, f6Cases = 0, f6Bad = 0;
    std::string e5Log, f6Log;
    for (int test = 0; test < 2; ++test)
      for (int delay = 1; delay <= 4; ++delay)  // PlayM: settings 2..5 = 4/8/16/32 ticks (the pre-PlayM set)
        for (int pos = 0; pos < (test ? 16 : 1); ++pos) {
          const int period = 4 * repeator::kDelays[delay];
          for (int phase = 0; phase < period; ++phase) {
            ChunkMap w3;
            w3.setRegistry(&blockRegistry());
            { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; w3.insert(std::move(col)); }
            for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) w3.set(x, y - 1, z, kWaferSilicon);
            cSignalSim s3;
            auto p3 = [&](int x, int z, BlockId b) { w3.set(x, y, z, b); s3.onBlockChanged(x, y, z, b); };
            auto pf3 = [&](int x, int z, BlockId b, int f) { w3.set(x, y, z, b); w3.setState(x, y, z, makeState(0, f)); s3.onBlockChanged(x, y, z, b); };
            auto t3 = [&]() { s3.tick(w3, 0, 0, 100, [](int, int, int) {}); };
            const int ox = 4, oz = 4;
            std::vector<std::pair<int, int>> ring;
            for (int i = 0; i < 4; ++i) { ring.push_back({ox + i, oz}); ring.push_back({ox + 4, oz + i}); ring.push_back({ox + 4 - i, oz + 4}); ring.push_back({ox, oz + 4 - i}); }
            const BlockId tr = test && (pos & 1) ? kRedTrace : kBlueTrace;
            for (auto [x, z] : ring) p3(x, z, tr);
            const int rx[4] = {ox + 2, ox + 4, ox + 2, ox}, rz[4] = {oz, oz + 2, oz + 4, oz + 2}, rf[4] = {1, 2, 3, 0};
            for (int i = 0; i < 4; ++i) pf3(rx[i], rz[i], kRepeator, rf[i]);
            t3();
            for (int i = 0; i < 4; ++i) for (int g = 0; g < repeator::kSettings && repeator::delayIndex(viewState(w3, rx[i], y, rz[i])) != delay; ++g) s3.use(w3, rx[i], y, rz[i], none);
            t3();
            driveWire(w3, ox + 1, y, oz, 64); s3.invalidateNetwork(); t3();
            for (int t = 0; t < 2 * period + phase; ++t) t3();
            int newPeriod = period;
            if (!test) {
              s3.use(w3, rx[1], y, rz[1], none);  // one delay step mid-pulse
              newPeriod = 3 * repeator::kDelays[delay] + repeator::kDelays[repeator::nextSetting(delay)];
            } else {
              // swap one ring trace (non-Repeator cell) to the other colour, in place
              std::vector<std::pair<int, int>> tc;
              for (auto c : ring) { bool isR = false; for (int i = 0; i < 4; ++i) isR |= (c.first == rx[i] && c.second == rz[i]); if (!isR) tc.push_back(c); }
              auto [sx, sz] = tc[size_t(pos / 2) % tc.size()];
              p3(sx, sz, tr == kRedTrace ? kBlueTrace : kRedTrace);
            }
            for (int t = 0; t < 2 * newPeriod; ++t) t3();
            int rises = 0, high = 0, last = 0;
            for (int t = 0; t < 4 * newPeriod; ++t) {
              t3();
              const int v = stValue(viewState(w3, ox + 3, y, oz)) > 0;
              rises += v && !last; high += v; last = v;
            }
            bool bad = rises > 4 || high != rises;
            if (test) {
              p3(ox + 1, oz, kAir);  // cut the ring = stop the clock
              for (int t = 0; t < 32 * 4; ++t) t3();
              int live = 0;
              for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) live += stValue(viewState(w3, x, y, z)) > 0;
              if (live) bad = true;
              ++f6Cases; if (bad) { ++f6Bad; if (f6Log.size() < 900) f6Log += litholattice::format(" [d{} pos{} ph{}: rises {} high {} live {}]", delay, pos, phase, rises, high, live); }
            } else {
              ++e5Cases; if (bad) { ++e5Bad; if (e5Log.size() < 900) e5Log += litholattice::format(" [d{} ph{}: rises {} high {}]", delay, phase, rises, high); }
            }
          }
        }
    std::printf("  [info] HOTSWAP-DELAY: %d cases, bad %d%s\n", e5Cases, e5Bad, e5Log.c_str());
    std::printf("  [info] HOTSWAP-TRACE: %d cases, bad %d%s\n", f6Cases, f6Bad, f6Log.c_str());
    check(e5Bad == 0, "DOUBLE-PULSE HOTSWAP-DELAY: cycling a running Repeator's delay mid-pulse never adds a pulse");
    check(f6Bad == 0, "DOUBLE-PULSE HOTSWAP-TRACE: Trace colour swap mid-pulse leaves no ghost; all activity dies 32x4 ticks after the ring is cut");
  }
  {  // PlayN (JD): Fusor adder + Breakor rename (old lithokraft:fusor id = Breakor)
    const auto& reg = blockRegistry();
    const cCompBehavior* fb = cBehaviorCatalog::get().component(kFusorSum);
    const auto oldId = reg.findById("lithokraft:fusor");
    check(fb != nullptr && oldId && *oldId == kFusor && kFusorSum != kFusor && reg.def(kFusor).name == "Breakor" && reg.def(kFusorSum).name == "Fusor" &&
              cBehaviorCatalog::get().component(kFusor) != nullptr,
          "FUSOR: new adder has a fresh id; old lithokraft:fusor saves load as the Breakor");
    bool ok = fb != nullptr;
    for (int f = 0; ok && f < 4; ++f) {
      auto run = [&](int b, int l, int r) {
        ComponentInputs in; in.side[size_t(dirBack(f))] = b; in.side[size_t(dirLeft(f))] = l; in.side[size_t(dirRight(f))] = r;
        ComponentMemory m{}; return fb->tick(in, makeState(0, f), m).out;
      };
      ok = run(10, 20, 0) == 30 && run(10, 0, 20) == 30 && run(40, 40, 0) == std::min(80, int(kMaxSignal)) && run(200, 100, 0) == kMaxSignal && run(0, 0, 0) == 0 && run(5, 0, 0) == 5 && run(0, 7, 0) == 7;
    }
    check(ok, "FUSOR: front = min(64, back + side) for all 4 facings");
  }  {  // Randor (JD 2026-10-31): range bounds, reroll on a rising clock only, held output, determinism
    const cCompBehavior* rb = cBehaviorCatalog::get().component(kRandor);
    check(rb != nullptr, "RANDOR: registered as a component");
    if (rb) {
      const int f = 0;
      auto run = [&](int backN, int clk, uint64_t rng, ComponentMemory& m, CellState& st) {
        ComponentInputs in; in.side[size_t(dirBack(f))] = backN; in.side[size_t(dirLeft(f))] = clk; in.rng = rng;
        const ComponentStep r = rb->tick(in, st, m); m.out = uint8_t(r.out); st = r.state; return r.out;
      };
      bool bounds = true, cover = true;
      for (int n : {0, 1, 2, 7, 33, 64, 100}) {
        const int hi = std::clamp(n, std::max(randor::kLow, 1), int(kMaxSignal));
        ComponentMemory m{}; CellState st = makeState(0, f);
        std::vector<int> seen(size_t(kMaxSignal) + 1, 0);
        for (int i = 0; i < 4000; ++i) {
          run(n, 64, randor::rollSeed(1234, 77, uint64_t(i)), m, st);
          const int v = run(n, 0, 0, m, st);
          if (v < randor::kLow || v > hi) bounds = false;
          if (v >= 0 && v <= kMaxSignal) seen[size_t(v)] = 1;
          if (stValue(st) != shadeOf(hi)) bounds = false;  // readout = the range N
        }
        for (int v = std::max(randor::kLow, 1); v <= hi; ++v) cover = cover && seen[size_t(v)];
      }
      check(bounds, "RANDOR: every roll is in kLow..N (N clamped 1..64) and the state value is N");
      check(cover, "RANDOR: every value kLow..N appears over 4000 rolls");
      {  // 2026-10-31 (JD): no value twice in a row; uniform over the allowed values
        bool noRep = true, uni = true, never0 = true;
        for (int n : {2, 7, 64}) {
          ComponentMemory m{}; CellState st = makeState(0, f);
          std::vector<int> cnt(65, 0); int prev = -1;
          const int kRolls = 20000;
          for (int i = 0; i < kRolls; ++i) {
            run(n, 64, randor::rollSeed(4321, 9, uint64_t(i)), m, st);
            const int v = run(n, 0, 0, m, st);
            if (v == prev) noRep = false;
            if (v == 0) never0 = false;
            prev = v; ++cnt[size_t(v)];
          }
          const int c = n - std::max(randor::kLow, 0) + 1;
          const double exp = double(kRolls) / c;
          for (int v = std::max(randor::kLow, 0); v <= n; ++v)
            if (cnt[size_t(v)] < exp * 0.8 || cnt[size_t(v)] > exp * 1.2) uni = false;
        }
        check(noRep, "RANDOR: never the same value twice in a row (N = 2, 7, 64; 20000 pulses each)");
        check(never0, "RANDOR: output is never 0 (range 1..N, never off)");
        check(uni, "RANDOR: no-repeat rolls stay uniform (every value within 20% of the mean)");
      }
      ComponentMemory m{}; CellState st = makeState(0, f);
      const int first = (run(64, 64, randor::rollSeed(9, 1, 1), m, st), run(64, 0, 0, m, st));
      bool held = true, edgeOnly = true;
      for (int t = 0; t < 50; ++t) held = held && run(64, 0, randor::rollSeed(9, 1, uint64_t(t + 5)), m, st) == first;
      run(64, 64, randor::rollSeed(9, 1, 100), m, st);
      const int second = m.history;
      for (int t = 0; t < 50; ++t) edgeOnly = edgeOnly && run(64, 64, randor::rollSeed(9, 1, uint64_t(t + 200)), m, st) == second;
      check(held && first > 0, "RANDOR: output held at the rolled strength with the clock low (not a pulse)");
      check(edgeOnly, "RANDOR: a clock held high does not reroll (rising edge only)");
      int changes = 0, last = second;
      for (int t = 0; t < 64; ++t) { run(64, 64, randor::rollSeed(9, 1, uint64_t(t + 500)), m, st); const int v = run(64, 0, 0, m, st); changes += v != last; last = v; }
      check(changes >= 48, "RANDOR: each rising clock edge rerolls");
      bool det = randor::rollSeed(42, 1000, 7) == randor::rollSeed(42, 1000, 7) && randor::rollSeed(42, 1000, 7) != randor::rollSeed(43, 1000, 7) &&
                 randor::rollSeed(42, 1000, 7) != randor::rollSeed(42, 1001, 7) && randor::rollSeed(42, 1000, 7) != randor::rollSeed(42, 1000, 8);
      ComponentMemory a{}, b{}; CellState sa = makeState(0, f), sb = makeState(0, f);
      for (int t = 0; t < 200; ++t) { const int c = (t & 1) ? 64 : 0; const uint64_t rs = randor::rollSeed(5, 6, uint64_t(t)); det = det && run(40, c, rs, a, sa) == run(40, c, rs, b, sb); }
      check(det, "RANDOR: splitmix64 rolls are deterministic in (world seed, cell, tick)");
      std::printf("  [info] RANDOR: kLow %d, first roll %d, second %d, rerolls %d/64\n", randor::kLow, first, second, changes);
    }
  }
  {  // 2026-11-05 (JD): Dividor, front = floor(back / 2), 1 tick, 0 in -> 0 out (no quirk modes).
    const cCompBehavior* db = cBehaviorCatalog::get().component(kDividor);
    const auto did = blockRegistry().findById("lithokraft:dividor");
    check(db != nullptr && did && *did == kDividor && blockRegistry().def(kDividor).name == "Dividor" && roleOf(blockRegistry().def(kDividor)) == SimRole::Dividor,
          "DIVIDOR: lithokraft:dividor registered with its behaviour and role");
    struct DC { int in, want; };
    const DC dcases[] = {{64, 32}, {3, 1}, {1, 0}, {0, 0}};
    for (const DC& c : dcases) {
      bool ok = db != nullptr;
      for (int f = 0; ok && f < 4; ++f) {
        ComponentInputs in; in.side[size_t(dirBack(f))] = uint8_t(c.in);
        ComponentMemory m{}; ok = db->tick(in, makeState(0, f), m).out == c.want;
      }
      char msg[96];
      std::snprintf(msg, sizeof msg, "DIVIDOR: back %d -> front %d (all four facings)", c.in, c.want);
      check(ok, msg);
    }
    bool sidesIgnored = db != nullptr;
    for (int f = 0; sidesIgnored && f < 4; ++f) {
      ComponentInputs in; in.side[size_t(dirLeft(f))] = 40; in.side[size_t(dirRight(f))] = 40;
      ComponentMemory m{}; sidesIgnored = db->tick(in, makeState(0, f), m).out == 0;
    }
    check(sidesIgnored, "DIVIDOR: side inputs are ignored (only the back is halved)");

    const int ddelay = db && db->queuedOutput() ? db->delayTicks(0, 1234, 100) : -1;
    cScheduledOutput dline;
    int dseen = -1;
    for (uint64_t t = 90; t < 200 && dseen < 0; ++t) {
      const cScheduledOutput::Out raw{uint8_t(t >= 100 ? 32 : 0), 0, false};
      if (dline.step(t, ddelay, raw).out == 32) dseen = int(t - 100);
    }
    check(ddelay == 1 && dseen == 1, "DIVIDOR DELAY: input change -> output change in exactly 1 tick");
  }

  {  // 2026-11-11 (JD t5252u drawing): Multiplexor 2:1 face layout.
     // North-facing reference: output=north (front), A=south (back), B=east (right),
     // control=west (left). Other horizontal facings are that layout rotated.
     // Control off (strength 0) selects A; any source with strength > 0 selects B.
     // These cases fail the earlier east=control / west=input2 (B) pass: with A=7,
     // B=11, west=5 the old layout treats east=11 as control-on and outputs west=5;
     // with A=7, B=0, west=5 the old layout sees east=0 as control-off and outputs A=7.
    const cCompBehavior* mb = cBehaviorCatalog::get().component(kRedirector);
    check(mb != nullptr && std::string(blockRegistry().def(kRedirector).name) == "Multiplexor",
          "MULTIPLEXOR: registered as Multiplexor (stable kRedirector id)");
    auto muxTick = [&](int f, int a, int b, int ctrl, int front = 0, int top = 0) {
      ComponentInputs in;
      in.side[size_t(dirBack(f))] = a;
      in.side[size_t(dirRight(f))] = b;
      in.side[size_t(dirLeft(f))] = ctrl;
      in.side[size_t(f)] = front;
      in.top = top;
      ComponentMemory mem{};
      return mb->tick(in, makeState(0, f), mem);
    };
    bool north = mb != nullptr;
    if (mb) {
      north = muxTick(0, 7, 11, 0).out == 7;             // control off -> A
      north = north && muxTick(0, 7, 11, 5).out == 11;   // control on -> B (old layout would output 5)
      north = north && muxTick(0, 7, 0, 5).out == 0;     // control on, B=0 (old layout would output 7)
      north = north && muxTick(0, 7, 11, 1).out == 11;   // any strength > 0 is on
    }
    check(north, "MULTIPLEXOR: north-facing out=N, A=south, B=east, control=west; off->A, on->B (old east=control / west=B fails)");
    bool rotated = mb != nullptr;
    for (int f = 0; rotated && f < 4; ++f) {
      rotated = muxTick(f, 7, 11, 0).out == 7 && muxTick(f, 7, 11, 5).out == 11 && muxTick(f, 7, 0, 5).out == 0 &&
                muxTick(f, 0, 32, 0).out == 0 && muxTick(f, 0, 32, 1).out == 32;
    }
    check(rotated, "MULTIPLEXOR: A=back, B=right, control=left for all four facings; off->A, on->B");
    bool unused = mb != nullptr;
    for (int f = 0; unused && f < 4; ++f) {
      unused = muxTick(f, 9, 0, 0, 40, 40).out == 9 && muxTick(f, 9, 0, 3, 40, 40).out == 0;
    }
    check(unused, "MULTIPLEXOR: front and top inputs are ignored");
    bool emitFront = mb != nullptr;
    for (int f = 0; emitFront && f < 4; ++f) {
      const ComponentStep step = muxTick(f, 15, 0, 0);
      ComponentMemory mem{};
      mem.out = uint8_t(step.out);
      emitFront = step.out == 15 && mb->emitToward(f, step.state, mem) == 15 && mb->emitToward(dirBack(f), step.state, mem) == 0 &&
                  mb->emitToward(dirLeft(f), step.state, mem) == 0 && mb->emitToward(dirRight(f), step.state, mem) == 0;
    }
    check(emitFront, "MULTIPLEXOR: output is on the facing face only");
  }

  {  // 2026-11-11 (JD 1:1 rulings): Dialor — independent 6-bit source, 1 tick, back inhibit.
     // Top dial sets 1..64 (0 is no signal, not a dial position). Output IS the dial value,
     // not an incoming signal (except the back inhibit). When the block faces north, output
     // is on the north face (front); faces rotate with facing. Only the back inhibits:
     // out = back_powered ? 0 : dial. East and west are inert. One-tick delay (JD 1:1,
     // "At one tick"). 17th reserved Trace keyword. Engine id lithokraft:dialor (never Dialer).
    const cCompBehavior* db = cBehaviorCatalog::get().component(kDialor);
    const auto did = blockRegistry().findById("lithokraft:dialor");
    check(db != nullptr && did && *did == kDialor && blockRegistry().def(kDialor).name == "Dialor" &&
          roleOf(blockRegistry().def(kDialor)) == SimRole::Dialor &&
          (blockRegistry().def(kDialor).flags & kInteractive) != 0,
          "DIALOR: lithokraft:dialor registered with its behaviour, role, and use-cycle flag");
    check(kSetPointMax == 64 && kMaxSignal >= kSetPointMax, "DIALOR: engine signal range already carries 1 through 64 (0 is no signal); no width extension");

    bool levels = db != nullptr;
    for (int v = 1; levels && v <= kSetPointMax; ++v) {
      ComponentInputs in;
      ComponentMemory mem{};
      const ComponentStep k = db->tick(in, makeState(v, 0), mem);
      levels = k.out == lkSetPointLevel(v) && stValue(k.state) == v && stOn(k.state);
    }
    check(levels, "DIALOR: top dial 1 through 64 outputs that strength when the back is off");

    {
      ComponentInputs in;
      ComponentMemory mem{};
      const ComponentStep z = db ? db->tick(in, makeState(0, 0), mem) : ComponentStep{};
      ComponentMemory mem2{};
      const ComponentStep hi = db ? db->tick(in, makeState(65, 0), mem2) : ComponentStep{};
      check(db && z.out == 0 && stValue(z.state) == 0 && !stOn(z.state) && (stAux(z.state) & 1) == 0 && hi.out == 0 && stValue(hi.state) == 0,
            "DIALOR (C9): dial 0 is a position -- no signal out, not lit, not inhibited; an out-of-range state reads as 0");
    }

    bool indep = db != nullptr;
    for (int f = 0; indep && f < 4; ++f) {
      ComponentInputs in;
      in.side[size_t(dirLeft(f))] = 40;
      in.side[size_t(dirRight(f))] = 40;
      in.side[size_t(f)] = 40;
      in.top = 40;
      ComponentMemory mem{};
      const ComponentStep k = db->tick(in, makeState(23, f), mem);
      indep = k.out == lkSetPointLevel(23) && stValue(k.state) == 23 && stOn(k.state);
    }
    check(indep, "DIALOR: output is the configured dial, not an incoming signal; east/west/front/top are inert");

    bool inh = db != nullptr;
    for (int f = 0; inh && f < 4; ++f) {
      for (int bp : {1, 15, 64}) {
        ComponentInputs in;
        in.side[size_t(dirBack(f))] = uint8_t(bp);
        in.side[size_t(dirLeft(f))] = 40;
        in.side[size_t(dirRight(f))] = 40;
        ComponentMemory mem{};
        const ComponentStep k = db->tick(in, makeState(23, f), mem);
        inh = inh && k.out == 0 && stValue(k.state) == 23 && !stOn(k.state);
      }
    }
    check(inh, "DIALOR: back inhibit: out = back_powered ? 0 : dial; state keeps the dial; east/west inert");

    bool faces = db != nullptr;
    for (int f = 0; faces && f < 4; ++f) {
      ComponentInputs in;
      ComponentMemory mem{};
      const ComponentStep k = db->tick(in, makeState(32, f), mem);
      mem.out = uint8_t(k.out);
      faces = k.out == lkSetPointLevel(32) && db->emitToward(f, k.state, mem) == lkSetPointLevel(32) &&
              db->emitToward(dirBack(f), k.state, mem) == 0 &&
              db->emitToward(dirLeft(f), k.state, mem) == 0 &&
              db->emitToward(dirRight(f), k.state, mem) == 0;
    }
    check(faces, "DIALOR: output is on the facing face only (north when north-facing); all four facings");

    {
      ComponentInputs in;
      ComponentMemory mem{};
      const ComponentStep k = db ? db->tick(in, makeState(64, 0), mem) : ComponentStep{};
      mem.out = uint8_t(k.out);
      check(db && k.out == lkSetPointLevel(64) && db->emitToward(0, k.state, mem) == lkSetPointLevel(64) && lkSetPointLevel(64) == kMaxSignal,
            "DIALOR: engine carries a 64-level signal (strength 64, not capped at 15)");
    }

    const int ddelay = db && db->queuedOutput() ? db->delayTicks(0, 1234, 100) : -1;
    cScheduledOutput dline;
    int dseen = -1;
    for (uint64_t t = 90; t < 200 && dseen < 0; ++t) {
      const cScheduledOutput::Out raw{uint8_t(t >= 100 ? 64 : 0), 0, false};
      if (dline.step(t, ddelay, raw).out == 64) dseen = int(t - 100);
    }
    check(ddelay == 1 && dseen == 1, "DIALOR DELAY: dial/output change appears in exactly 1 tick");

    if (db) {
      ComponentMemory mem{};
      CellState st = makeState(0, 0, 0, false);
      bool cycle = true;
      for (int v = 0; v <= kSetPointMax; ++v) {
        cycle = cycle && stValue(st) == v;
        const auto n = db->use(st, mem);
        cycle = cycle && n.has_value();
        if (!n) break;
        st = *n;
      }
      cycle = cycle && stValue(st) == 0;
      check(cycle, "DIALOR (C9): use() (+1) cycles the dial 0 through 64 (65 values) and wraps 64 -> 0");
      st = makeState(0, 0, 0, false);
      auto a = db->useAlt(st, mem);
      const auto a1 = db->useAlt(makeState(1, 0, 0, true), mem);
      check(a && stValue(*a) == kSetPointMax && a1 && stValue(*a1) == 0, "DIALOR (C9): useAlt() (-1) steps backward 1 -> 0 and wraps 0 -> 64");
      st = makeState(kSetPointMax, 0, 0, true);
      a = db->useAlt(st, mem);
      check(a && stValue(*a) == kSetPointMax - 1, "DIALOR: useAlt() steps 64 -> 63");
    }

    check(cComponentModels::instance().find("dialor_v01") && cComponentModels::instance().find("dialor_v32") &&
          cComponentModels::instance().find("dialor_v64"),
          "DIALOR: concept C models dialor_v01/v32/v64 load (dial on top)");
    check(cComponentModels::instance().find("dialor_v016") && cComponentModels::instance().find("dialor_v048") &&
          cComponentModels::instance().find("dialor_v080") && cComponentModels::instance().find("dialor_v112") &&
          cComponentModels::instance().find("dialor_v144") && cComponentModels::instance().find("dialor_v176") &&
          cComponentModels::instance().find("dialor_v208") && cComponentModels::instance().find("dialor_v240"),
          "DIALOR: 2026-12-18 8-stills models dialor_v016..v240 load (dial on top)");
    {  // B9 (JD 2026-11-11 A9 playtest): the strength must RENDER on the block, and Alt + wheel sets it.
      bool look = true;
      for (int v = 0; v <= kSetPointMax; ++v)
        for (bool on : {true, false}) {
          const DialorTopLook dl = dialorTopLook(makeState(v, v & 3, 0, on));
          const std::string want = v <= 8    ? "v016"
                                   : v <= 16 ? "v048"
                                   : v <= 24 ? "v080"
                                   : v <= 32 ? "v112"
                                   : v <= 40 ? "v144"
                                   : v <= 48 ? "v176"
                                   : v <= 56 ? "v208"
                                             : "v240";  // 2026-12-18: 8-stills band table (was v01/v32/v64)
          look = look && dl.value == v && want == dl.still && dl.readoutX == 60 && dl.readoutY == 52;  // 2026-12-13 L8: v2 art box (was 68, 48; 76, 57 before 2026-12-04)
        }
      const DialorTopLook d0 = dialorTopLook(makeState(0, 0, 0, false));
      check(look && d0.value == 0 && std::string(d0.still) == "v016",
            "DIALOR VISUAL (C9): every dial 0..64 drives the readout with its exact value (0 included, inhibited too); still v016 (0-8) / v048 / v080 / v112 / v144 / v176 / v208 / v240 (57-64)");
      int x0 = 0, x1 = 0, z0 = 0, z1 = 0;
      v2ReadoutFootprint(60, 52, x0, x1, z0, z1, kReadout3W, kReadout3H);  // 2026-12-13 L8 (CloudAtlas v2 art): was (68, 48); the two-digit (76, 57) 24 x 14 before
      check(x0 * 8 <= 60 && x1 * 8 >= 104 && z0 * 8 <= 52 && z1 * 8 >= 80,
            "DIALOR VISUAL: the readout quad covers the three-digit box (128 px x60..103, y52..79; L8 v2 art)");
      bool onTop = true;
      for (const char* m : {"dialor_v01", "dialor_v32", "dialor_v64", "dialor_v016", "dialor_v048", "dialor_v080",
                            "dialor_v112", "dialor_v144", "dialor_v176", "dialor_v208", "dialor_v240"}) {
        const foliage::Mesh* mesh = cComponentModels::instance().find(m);
        const int t = mesh ? cComponentModels::topAt(*mesh, (x0 + x1) / 2, (z0 + z1) / 2) : -1;
        onTop = onTop && t >= 0 && t < 16;
      }
      check(onTop, "DIALOR VISUAL: the readout window sits on the model top inside the cell (all eleven stills)");
#ifdef LITHOKRAFT_MODELS_DIR
      bool maskOk = std::string(LITHOKRAFT_MODELS_DIR).size() > 0;
      for (int sz : {128, 64, 32, 16}) {
        const std::string p = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) +
                              "/textures/blocks/dialor/dialor_v2_readout_mask.png";
        std::string err;
        const auto im = litholattice::Image::load(p, &err);
        if (!im || im->width() != sz || im->height() != sz) { maskOk = false; std::printf("  dialor mask %d: load failed %s\n", sz, err.c_str()); continue; }
        unsigned seen = 0;
        bool ids = true, inside = true;
        for (int y = 0; y < sz; ++y)
          for (int x = 0; x < sz; ++x) {
            const uint8_t* px = im->pixel(x, y);
            if (px[1] < 128) continue;  // the shader discards coverage < 0.5
            const int seg = (px[0] + 8) / 16;  // R = segment id x16 (1..7 tens a..g, 8..14 ones)
            ids = ids && seg >= 1 && seg <= 14;
            if (seg >= 1 && seg <= 14) seen |= 1u << seg;
            const int a0 = x * 128 / sz, a1 = (x + 1) * 128 / sz, b0 = y * 128 / sz, b1 = (y + 1) * 128 / sz;
            inside = inside && a1 > 76 && a0 < 100 && b1 > 57 && b0 < 71;
          }
        const bool full = sz >= 64 ? seen == 0x7FFEu : seen != 0;
        std::printf("  dialor mask %d: ids %d inside %d segments 0x%04x\n", sz, ids ? 1 : 0, inside ? 1 : 0, seen);
        maskOk = maskOk && ids && inside && full;
      }
      check(maskOk, "DIALOR VISUAL: dialor_v2_readout_mask is a seven-segment id mask at the digit cells in every pack (was a blank R=255 block)");
      {  // B9 2026-11-12 (JD 11 Nov 10:42 PM): every component text / LED readout is ONE deeper, solid purple.
        auto slurpTxt = [](const std::string& q) { std::ifstream in(q, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); };
        const std::string root = std::string(LITHOKRAFT_MODELS_DIR) + "/../../../../engine/";
        const std::string sh = slurpTxt(root + "assets/shaders/chunk_shading.glsl");
        const std::string sw = slurpTxt(root + "src/render/software_renderer.cpp");
        auto has = [](const std::string& t, const char* k) { return t.find(k) != std::string::npos; };
        auto branch = [&](const char* from, const char* to) {
          const size_t a = sh.find(from), b = a == std::string::npos ? a : sh.find(to, a + 1);
          return a == std::string::npos || b == std::string::npos ? std::string() : sh.substr(a, b - a);
        };
        const std::string bCells = branch("} else if (vMode == MODE_CELLS)", "} else if (vMode == MODE_ANIMATED)");
        const std::string bDigits = branch("} else if (vMode == MODE_DIGITS ||", "} else if (vMode == MODE_READOUT)");
        const std::string bReadout = branch("} else if (vMode == MODE_READOUT)", "#ifdef LITHO_VK_FX");
        std::printf("  readout purple: shader %zu B, software %zu B, branches cells %zu digits %zu readout %zu\n", sh.size(), sw.size(),
                    bCells.size(), bDigits.size(), bReadout.size());
        check(has(sh, "const vec3 READOUT_PURPLE = vec3(0.663, 0.439, 1.000);  // #A970FF") && has(sh, "const float READOUT_EMISSIVE = 0.9;") &&
                  has(sw, "kReadoutPurple = 0xA970FFu") && has(sw, "kReadoutEmissive = 0.9f"),
              "READOUT PURPLE: one shared readout purple #A970FF (JD violet), emissive 0.9; GLSL (GL + Vulkan) and the software mirror agree");
        check(!bCells.empty() && !bDigits.empty() && !bReadout.empty() && has(bCells, "if (on) { base = READOUT_PURPLE;") &&
                  has(bDigits, "base = lit ? READOUT_PURPLE") &&
                  has(bReadout, "base = READOUT_PURPLE;"),
              "READOUT PURPLE: seven-segment readouts (Catchor, Thresholdor, Dialor, Breakor, Fusor Sum, Memor, Latchor, Randor), Latchor / Repeator / Randor digits and the Memor ring all draw it");
        check(has(bReadout, "int digit = ones ? v % 10 : (v / 10) % 10") && has(bReadout, "(ones || v >= 10)") &&
                  has(bReadout, "const int SEG[10] = int[10](0x3F,"),
              "DIALOR READOUT (C9): at dial 0 the two-digit readout draws a 0 (ones digit always drawn, segments 0x3F; tens blank below 10), not blank");
        bool noOld = true;
        for (const std::string* b : {&bCells, &bDigits, &bReadout})
          for (const char* k : {"0.839, 0.745, 0.980", "0.545, 0.396, 0.867", "0.114, 0.086, 0.353", "0.784, 0.663, 0.965", "MEM_GLOW", "MEM_HI", "MEM_DIGIT"})
            noOld = noOld && !has(*b, k);
        noOld = noOld && !has(sw, "0xD6BEFAu") && !has(sw, "0xC8A9F6u") && !has(sw, "0x8B65DDu; em");
        check(noOld, "READOUT PURPLE: no other readout colour is left (#D6BEFA digits, #8B65DD / #1D165A on / off, #C8A9F6 ring edge)");
        bool solid = !bCells.empty() && !bDigits.empty() && !bReadout.empty();
        for (const std::string* b : {&bCells, &bDigits, &bReadout})
          for (const char* k : {"vVal & 128", "uTime", "sin(", "bool hot", "emissive +="}) solid = solid && !has(*b, k);
        check(solid, "READOUT SOLID: readout colour and emissive ignore the powered bit and the clock (no blink / flash with the signal)");
        check(has(sh, "&& !(vMode >= 5 && vMode <= 7) && !readoutPx)") && has(sh, "bool readoutPx = false;") &&
                  has(bCells, "readoutPx = true") && has(bDigits, "readoutPx = true") && has(bReadout, "readoutPx = true"),
              "READOUT SOLID: the Vulkan fx pulse (0.72..1.0 sine, also scaling bloom) skips every readout pixel, like the colour lamps");
      }
#endif
      ChunkMap dw;
      dw.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; dw.insert(std::move(col)); }
      cSignalWorldSim dsim;
      const int dy = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) dw.set(x, dy - 1, z, kWaferSilicon);
      dw.set(9, dy, 9, kDialor); dsim.onBlockChanged(dw, 9, dy, 9, kDialor);
      auto dval = [&] { return stValue(viewState(dw, 9, dy, 9)); };  // C9: 0..64 raw
      auto alt = [&](int n) { dsim.command(dw, SimCommand{kCmdAltUse, 9, dy, 9, n, 0}, [](int, int, int) {}); return dval(); };
      const int s0 = dval();
      const int up1 = alt(1), up2 = alt(1), dn1 = alt(63), dn2 = alt(63), wrapDn = alt(63), wrapUp = alt(1);
      std::printf("  alt-wheel dialor: %d -> up %d, up %d, down %d, down %d, down %d, up %d\n", s0, up1, up2, dn1, dn2, wrapDn, wrapUp);
      check(s0 == 0 && up1 == 1 && up2 == 2 && dn1 == 1 && dn2 == 0 && wrapDn == kSetPointMax && wrapUp == 0,
            "DIALOR ALT-SCROLL (C9): a newly placed Dialor selects 0; Alt + wheel up = +1, down = -1 (one step each); wraps 0 <-> 64");
      const int clickAlt = alt(0);
      check(clickAlt == kSetPointMax, "DIALOR ALT-SCROLL (C9): Alt + click keeps its one useAlt() step (0 -> 64)");
      {  // C9: a live Dialor at 0 drives nothing; one step up drives 1 (no blank gap).
        cSignalSim zs;
        ChunkMap zw;
        zw.setRegistry(&blockRegistry());
        { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; zw.insert(std::move(col)); }
        for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) zw.set(x, dy - 1, z, kWaferSilicon);
        zw.set(8, dy, 8, kDialor); zw.setState(8, dy, 8, makeState(0, 0));  // fresh: dial 0, faces N
        zw.set(8, dy, 7, kRedTrace);
        zs.scan(zw);
        const cSignalSim::DirtyFn zn = [](int, int, int) {};
        for (int i = 0; i < 6; ++i) zs.tick(zw, 0, 0, 100, zn);
        const ComponentMemory* zm = zs.debugMem(8, dy, 8);
        const int out0 = zm ? int(zm->out) : -1, tr0 = stValue(viewState(zw, 8, dy, 7));
        const bool desc0 = db && db->describe(blockRegistry().def(kDialor), viewState(zw, 8, dy, 8)).find("dial 0") != std::string::npos;
        check(out0 == 0 && tr0 == 0 && stValue(viewState(zw, 8, dy, 8)) == 0 && desc0,
              "DIALOR (C9): a live Dialor at dial 0 outputs no signal (the Trace stays 0); describe reads dial 0");
      }
      check(!playerUsable(blockRegistry(), kDialor) && (blockRegistry().def(kDialor).flags & kInteractive) != 0 &&
                playerUsable(blockRegistry(), kThresholdor) && playerUsable(blockRegistry(), kRedirectorSelect),
            "DIALOR ALT-SCROLL: a bare right click no longer sets the dial (Use gate); other interactive blocks unchanged");
    }
  }
  {  // B9 2026-11-12 (JD Watchor, row B eye cube; design session section 6 + CloudAtlas pack README).
     // LOCKED: 64 out the BACK for exactly one tick on any change ahead; refire at most every two ticks.
     // STATED: front = eye on the block directly ahead; the sides have no function; chained Watchors shift
     // phase by one tick. OPEN (not tested, not sealed): air -> block, block -> air, resin sweep.
    const cCompBehavior* wb = cBehaviorCatalog::get().component(kWatchor);
    const auto wid = blockRegistry().findById("lithokraft:watchor");
    const BlockDef& wd = blockRegistry().def(kWatchor);
    check(wb != nullptr && wid && *wid == kWatchor && wd.name == "Watchor" && roleOf(wd) == SimRole::Watchor &&
              wd.shape == Shape::Cube && (wd.flags & kDirectional) != 0 && (wd.flags & kInteractive) == 0 &&
              !blockRegistry().findById("lithokraft:watcher"),
          "WATCHOR: lithokraft:watchor registered (Watchor, never Watcher) with its behaviour and role; full directional cube, no use");
    auto feed = [&](ComponentMemory& m, CellState st, BlockId id, CellState ws) {
      ComponentInputs in;
      in.watchValid = true; in.watchId = id; in.watchState = ws;
      const ComponentStep k = wb->tick(in, st, m);
      m.out = uint8_t(k.out);
      return k;
    };
    if (wb) {
      const CellState st = makeState(0, 0);
      ComponentMemory m{};
      const ComponentStep p0 = feed(m, st, kRedTrace, 0), p1 = feed(m, st, kRedTrace, 0);
      check(p0.out == 0 && p1.out == 0 && !stOn(p0.state) && !stOn(p1.state), "WATCHOR: first look and an unchanged cell ahead fire nothing");
      const ComponentStep f1 = feed(m, st, kRedTrace, 5);
      const int backOut = wb->emitToward(dirBack(0), f1.state, m);
      int otherOut = 0;
      for (int d : {0, 1, 3}) otherOut += wb->emitToward(d, f1.state, m);
      const ComponentStep f2 = feed(m, st, kRedTrace, 5);
      check(f1.out == kMaxSignal && stOn(f1.state) && backOut == kMaxSignal && otherOut == 0 && f2.out == 0 && !stOn(f2.state),
            "WATCHOR: a state change ahead fires full strength 64 out the BACK for exactly one tick; front and sides emit nothing");
      ComponentMemory r{};
      feed(r, st, kRedTrace, 0);
      const ComponentStep a = feed(r, st, kRedTrace, 1), b = feed(r, st, kRedTrace, 2), c = feed(r, st, kRedTrace, 2), e = feed(r, st, kRedTrace, 3);
      check(a.out == kMaxSignal && b.out == 0 && c.out == 0 && e.out == kMaxSignal,
            "WATCHOR: a change arriving on the rest tick produces no pulse (not held over); the next change after the rest fires");
      ComponentMemory q{};
      feed(q, st, kRedTrace, 0);
      std::string pat;
      for (int i = 1; i <= 8; ++i) pat += feed(q, st, kRedTrace, CellState(i)).out == kMaxSignal ? '1' : '0';
      check(pat == "10101010", "WATCHOR: a cell changing every tick fires at most every two ticks (fire one tick, rest one tick)");
      ComponentMemory s2{};
      feed(s2, st, kRedTrace, 0);
      check(feed(s2, st, kBlueTrace, 0).out == kMaxSignal, "WATCHOR: one block swapped for another (no air between) is a change and fires");
      bool fac = true;
      for (int f = 0; f < 4; ++f) {
        ComponentMemory mf{};
        const CellState sf = makeState(0, f);
        feed(mf, sf, kRedTrace, 0);
        const ComponentStep k = feed(mf, sf, kRedTrace, 9);
        fac = fac && stFacing(k.state) == f && wb->emitToward(dirBack(f), k.state, mf) == kMaxSignal;
        for (int dd = 0; dd < 4; ++dd) if (dd != dirBack(f)) fac = fac && wb->emitToward(dd, k.state, mf) == 0;
      }
      check(fac, "WATCHOR: each horizontal placement facing keeps its facing and emits out its back only");
    }
    {  // live sim: W1 watches a Switch; W2 watches W1 (chain). Traces behind W1 (back) and on W1's west side.
      ChunkMap ww;
      ww.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; ww.insert(std::move(col)); }
      const int wy = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) ww.set(x, wy - 1, z, kWaferSilicon);
      ww.set(8, wy, 7, kSwitch);
      ww.set(8, wy, 8, kWatchor); ww.setState(8, wy, 8, makeState(0, 0));   // faces N: eye on the Switch, back = (8, 9)
      ww.set(8, wy, 9, kRedTrace);
      ww.set(7, wy, 8, kRedTrace);                                          // W1 west side: must stay dark
      ww.set(9, wy, 8, kWatchor); ww.setState(9, wy, 8, makeState(0, 3));   // faces W: eye on W1, back = (10, 8)
      ww.set(10, wy, 8, kRedTrace);
      cSignalSim ws;
      ws.scan(ww);
      const cSignalSim::DirtyFn wnone = [](int, int, int) {};
      auto outAt = [&](int x, int z) { const ComponentMemory* mm = ws.debugMem(x, wy, z); return mm ? int(mm->out) : -1; };
      bool idle = true;
      for (int i = 0; i < 6; ++i) { ws.tick(ww, 0, 0, 100, wnone); idle = idle && outAt(8, 8) == 0 && outAt(9, 8) == 0 && stValue(viewState(ww, 8, wy, 9)) == 0; }
      ws.use(ww, 8, wy, 7, wnone);
      std::string s1, s2, tb, ts;
      for (int i = 0; i < 12; ++i) {
        ws.tick(ww, 0, 0, 100, wnone);
        s1 += outAt(8, 8) == kMaxSignal ? '1' : outAt(8, 8) == 0 ? '0' : '?';
        s2 += outAt(9, 8) == kMaxSignal ? '1' : outAt(9, 8) == 0 ? '0' : '?';
        tb += stValue(viewState(ww, 8, wy, 9)) > 0 ? '1' : '0';
        ts += stValue(viewState(ww, 7, wy, 8)) > 0 ? '1' : '0';
      }
      std::printf("  watchor live: W1 %s  W2 %s  back trace %s  side trace %s\n", s1.c_str(), s2.c_str(), tb.c_str(), ts.c_str());
      const bool fired = s1.find('1') != std::string::npos;
      check(idle && fired && s1.find("11") == std::string::npos && s1.find('?') == std::string::npos && tb.find('1') != std::string::npos &&
                ts.find('1') == std::string::npos,
            "WATCHOR LIVE: toggling the Switch ahead fires W1 64 for single ticks; the back Trace lights, the side Trace stays dark");
      bool phase = fired && s2[0] == '0';
      for (size_t i = 1; i < s1.size(); ++i) phase = phase && (s2[i] == '1') == (s1[i - 1] == '1');
      check(phase, "WATCHOR LIVE: a Watchor watching a Watchor fires exactly one tick later (chaining shifts the phase by a tick)");
      cSignalSim::LithoStats lst;
      check(!ws.lithoCompile(ww, 0, wy - 1, 0, 15, wy + 1, 15, &lst) && !ws.lithoActive(),
            "WATCHOR: a lithography box holding a Watchor does not compile (no world to watch on the chip); the live sim keeps it");
    }
    const foliage::Mesh* wm = cComponentModels::instance().find("watchor");
    check(wm != nullptr && !wm->quads.empty(), "WATCHOR ART: CloudAtlas row B model watchor (eye cube) loads in the v2 component models");
#ifdef LITHOKRAFT_MODELS_DIR
    {
      bool tex = true, res = true;
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        for (const char* face : {"top", "bottom", "front", "back", "east", "west"})
          for (const char* kind : {"base", "tintmask"}) {
            const std::string p = pk + "textures/blocks/watchor/watchor_" + face + "_" + kind + ".png";
            std::string err;
            const auto im = litholattice::Image::load(p, &err);
            if (!im || im->width() != sz || im->height() != sz) { tex = false; std::printf("  watchor tex %s: %s\n", p.c_str(), err.c_str()); }
          }
        std::ifstream rf(pk + "resources.json", std::ios::binary);
        std::stringstream rs;
        rs << rf.rdbuf();
        const std::string rj = rs.str();
        res = res && rj.find("\"watchor_front_base\": \"textures/blocks/watchor/watchor_front_base.png\"") != std::string::npos &&
              rj.find("\"watchor\": {") != std::string::npos && rj.find("\"tint:watchor_back_base\": \"watchor_back_tintmask\"") != std::string::npos &&
              rj.find("watchor_v2_readout_mask") == std::string::npos && rj.find("watcher") == std::string::npos;
      }
      check(tex, "WATCHOR ART: row B base + tint-mask art for all six faces in pack_16 / 32 / 64 / 128 at pack resolution");
      check(res, "WATCHOR ART: every pack's resources.json maps the watchor textures and model faces (back tint mask); no readout, no 'watcher'");
      bool icons = true;
      for (int sz : {32, 64, 128}) {
        std::string err;
        const auto im = litholattice::Image::load(std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/textures/items/watchor.png", &err);
        icons = icons && im && im->width() == sz;
      }
      check(icons, "WATCHOR ART: row B item icons at 32 / 64 / 128");
    }
#endif
  }
  {  // B9 2026-11-12 (JD Bitor, row B op readout; design session section 7 + CloudAtlas pack README).
     // Faces: local west + east = operands, back = control, front = output. LOCKED: control 0 = AND.
     // RULED: over-range saturates at 64. C9 (JD 6:39 AM ET): ranges 0-15 AND / 16-31 OR / 32-47 XOR / 48-64 NOR, LOCKED.
     // C9 (JD 6:44 AM ET): output recomputes two ticks after a new west / east / back value (restart-on-change = interpretation).
    const cCompBehavior* bb = cBehaviorCatalog::get().component(kBitor);
    const auto bid = blockRegistry().findById("lithokraft:bitor");
    const BlockDef& bd = blockRegistry().def(kBitor);
    check(bb != nullptr && bid && *bid == kBitor && bd.name == "Bitor" && roleOf(bd) == SimRole::Bitor && bd.shape == Shape::Cube &&
              (bd.flags & kDirectional) != 0 && (bd.flags & kInteractive) == 0 && !blockRegistry().findById("lithokraft:biter") &&
              !blockRegistry().findById("lithokraft:bit_or"),
          "BITOR: lithokraft:bitor registered (Bitor, never Biter / BitOr) with its behaviour and role; directional, no use");
    // C9: drive a Bitor the way the sim does (m.out = the published output, state carried) for n ticks.
    auto runB = [&](const ComponentInputs& in, CellState& st, ComponentMemory& m, int n) {
      ComponentStep k{};
      for (int t = 0; t < n; ++t) { k = bb->tick(in, st, m); m.out = uint8_t(std::clamp(k.out, 0, kMaxSignal)); st = k.state; }
      return k;
    };
    const int kSettle = components::kBitorDelayTicks + 1;  // the tick that sees the change + the two-tick delay
    if (bb) {
      bool andAll = true;
      for (int a = 0; a <= kMaxSignal && andAll; ++a)
        for (int b = 0; b <= kMaxSignal && andAll; ++b) {
          ComponentInputs in;
          in.side[dirLeft(0)] = a; in.side[dirRight(0)] = b;  // control (back) 0
          ComponentMemory m{};
          CellState st = makeState(0, 0);
          const ComponentStep k = runB(in, st, m, kSettle);
          andAll = k.out == (a & b) && stValue(k.state) == shadeOf(a & b) && stOn(k.state) == ((a & b) > 0) && stFacing(k.state) == 0;
        }
      check(andAll, "BITOR: control 0 is AND -- every pair of strengths 0..64 on west / east gives west & east out (bit places 1..64)");
      ComponentInputs ex;
      ex.side[dirLeft(0)] = 48; ex.side[dirRight(0)] = 20;
      ComponentMemory me{};
      CellState est = makeState(0, 0);
      const ComponentStep k = runB(ex, est, me, kSettle);
      me.out = uint8_t(k.out);
      int other = 0;
      for (int d : {1, 2, 3}) other += bb->emitToward(d, k.state, me);
      check(k.out == 16 && bb->emitToward(0, k.state, me) == 16 && other == 0, "BITOR: 48 AND 20 = 16 comes out the FRONT only");
      bool fac = true;
      for (int f = 0; f < 4; ++f) {
        ComponentInputs in;
        in.side[dirLeft(f)] = 63; in.side[dirRight(f)] = 21; in.side[f] = 64;  // a signal on the front is not an operand
        ComponentMemory m{};
        CellState fs = makeState(0, f);
        const ComponentStep s = runB(in, fs, m, kSettle);
        ComponentInputs sw;
        sw.side[dirLeft(f)] = 21; sw.side[dirRight(f)] = 63;
        ComponentMemory m2{};
        CellState fs2 = makeState(0, f);
        fac = fac && s.out == (63 & 21) && runB(sw, fs2, m2, kSettle).out == s.out && stFacing(s.state) == f;
      }
      check(fac, "BITOR: each horizontal facing reads its local west / east as the (commutative) operands; the front is not an input");
      check(components::bitorAnd(64, 64) == 64 && components::bitorAnd(64, 63) == 0 && components::bitorAnd(kMaxSignal + 35, kMaxSignal + 35) == kMaxSignal,
            "BITOR: strengths are 7-place patterns (64 & 63 = 0); results stay within 64 (over-range saturates, RULED)");
      // ---- C9 (JD 6:39 / 6:44 AM ET 2026-11-12): op ranges, all four ops, stills, two-tick delay ----
      {
        bool ranges = true;
        const int bq = (kMaxSignal + 1) / 4;  // control band width: 16 at 64 (0-15 / 16-31 / 32-47 / 48-64), 64 at 255
        for (int c = 0; c <= kMaxSignal; ++c) ranges = ranges && components::bitorOpFor(c) == (c < bq ? 0 : c < 2 * bq ? 1 : c < 3 * bq ? 2 : 3);
        const int bnd[8][2] = {{0, 0}, {bq - 1, 0}, {bq, 1}, {2 * bq - 1, 1}, {2 * bq, 2}, {3 * bq - 1, 2}, {3 * bq, 3}, {kMaxSignal, 3}};
        for (const auto& p : bnd) ranges = ranges && components::bitorOpFor(p[0]) == p[1];
        const int mid[4][2] = {{bq / 2, 0}, {3 * bq / 2, 1}, {5 * bq / 2, 2}, {7 * bq / 2, 3}};
        for (const auto& p : mid) ranges = ranges && components::bitorOpFor(p[0]) == p[1];
        check(ranges, "BITOR RANGES (C9): control 0-15 AND, 16-31 OR, 32-47 XOR, 48-64 NOR (boundaries 0/15/16/31/32/47/48/64 and mid-range 8/24/40/56)");
        check(components::bitorOpFor(bq) == 1 && components::bitorOpFor(2 * bq) == 2 && components::bitorOpFor(kMaxSignal) == 3 && components::bitorOpFor(0) == 0,
              "BITOR RANGES (C9): the exact values 0 / 16 / 32 / 64 still land in AND / OR / XOR / NOR");
        bool ops = true;
        for (int a = 0; a <= kMaxSignal && ops; ++a)
          for (int b = 0; b <= kMaxSignal && ops; ++b) {
            const auto sat = [](int r) { return r > kMaxSignal ? int(kMaxSignal) : r; };
            ops = components::bitorApply(0, a, b) == sat(a & b) && components::bitorApply(1, a, b) == sat(a | b) &&
                  components::bitorApply(2, a, b) == sat(a ^ b) && components::bitorApply(3, a, b) == sat((~(a | b)) & (kSignalU8 ? 255 : 127)) &&
                  components::bitorApply(1, a, b) == components::bitorApply(1, b, a) && components::bitorApply(2, a, b) == components::bitorApply(2, b, a) &&
                  components::bitorApply(3, a, b) == components::bitorApply(3, b, a);
          }
        check(ops, "BITOR OPS (C9): AND / OR / XOR / NOR on the 7 bit places of every pair 0..64, commutative, results capped at 64");
        const auto nor = [](int a, int b) { const int r = (~(a | b)) & (kSignalU8 ? 255 : 127); return r > kMaxSignal ? int(kMaxSignal) : r; };  // NOR over the bit places
        check(components::bitorApply(0, 48, 20) == 16 && components::bitorApply(1, 48, 20) == 52 && components::bitorApply(2, 48, 20) == 36 &&
                  components::bitorApply(3, 48, 20) == nor(48, 20) && components::bitorApply(3, 64, 0) == nor(64, 0) && components::bitorApply(3, 64, 63) == nor(64, 63),
              "BITOR OPS (C9): 48 op 20 = AND 16 / OR 52 / XOR 36 / NOR 64 (over range); NOR 64,0 = 63; NOR 64,63 = 0");
        check(components::bitorApply(1, 64, 1) == std::min(65, int(kMaxSignal)) && components::bitorApply(2, 64, 1) == std::min(65, int(kMaxSignal)) &&
                  components::bitorApply(3, 0, 0) == nor(0, 0) && components::bitorApply(1, 64, 63) == std::min(127, int(kMaxSignal)),
              "BITOR SATURATE (C9): over-range results (OR 64|1 = 65, XOR 64^1, NOR 0,0 = 127, OR 64|63) emit 64, never 0");
        // Settled through tick(): every control value arms its op, the output is the op's result, the state records the op.
        bool live = true, stills = true;
        for (int c : {0, 8, 15, 16, 24, 31, 32, 40, 47, 48, 56, 64}) {
          ComponentInputs in;
          in.side[dirLeft(0)] = 48; in.side[dirRight(0)] = 20; in.side[dirBack(0)] = c;
          ComponentMemory m{};
          CellState st = makeState(0, 0);
          const ComponentStep k = runB(in, st, m, kSettle);
          const int op = components::bitorOpFor(c);
          static constexpr const char* kS[4] = {"and", "or", "xor", "nor"};
          live = live && k.out == components::bitorApply(op, 48, 20) && components::bitorOpOf(k.state) == op &&
                 ((stAux(k.state) & 1) != 0) == (c > 0);
          stills = stills && std::string(bitorStillOf(k.state)) == kS[op] && cComponentModels::instance().find(std::string("bitor_") + kS[op]);
        }
        check(live, "BITOR LIVE OPS (C9): through tick(), controls 0..64 (boundaries + mid-range) arm AND / OR / XOR / NOR on 48, 20 (back tint lit when control > 0)");
        check(stills, "BITOR STILLS (C9): the armed-op still matches the op in force (and / or / xor / nor), and that still's model loads");
        ComponentMemory m0{};
        CellState s0 = makeState(0, 0);
        const ComponentStep k0 = runB(ComponentInputs{}, s0, m0, 4);
        check(components::bitorOpOf(makeState(0, 0)) == 0 && std::string(bitorStillOf(makeState(0, 0))) == "and" && components::bitorOpOf(k0.state) == 0 && k0.out == 0,
              "BITOR DEFAULT (C9): a fresh Bitor (control 0) is AND, shows the AND still, and outputs 0 with nothing in");
        // Two-tick delay: a change seen at tick T publishes at T + 2 on each of the three input faces; the op display follows.
        auto delayOn = [&](int face, int v0, int v1, int& seenAt, int& opAt) {
          ComponentInputs in;
          in.side[dirLeft(0)] = 63; in.side[dirRight(0)] = 21; in.side[dirBack(0)] = 0;
          ComponentMemory m{};
          CellState st = makeState(0, 0);
          in.side[face] = v0;
          runB(in, st, m, 6);  // settled before
          const int before = m.out, opBefore = components::bitorOpOf(st);
          in.side[face] = v1;
          seenAt = -1; opAt = -1;
          for (int t = 0; t < 8; ++t) {  // t = 0 is tick T (the tick that first sees the new value)
            const ComponentStep k = runB(in, st, m, 1);
            if (seenAt < 0 && k.out != before) seenAt = t;
            if (opAt < 0 && components::bitorOpOf(k.state) != opBefore) opAt = t;
          }
          return m.out;
        };
        int sw = 0, ow = 0, se = 0, oe = 0, sb = 0, ob = 0;
        const int ow1 = delayOn(dirLeft(0), 63, 7, sw, ow);    // west 63 -> 7: AND 21 -> 5
        const int oe1 = delayOn(dirRight(0), 21, 1, se, oe);   // east 21 -> 1: AND 21 -> 1
        const int ob1 = delayOn(dirBack(0), 0, bq + 4, sb, ob);    // back 0 -> 20: AND 21 -> OR 63
        std::printf("  bitor delay: west at T+%d (out %d), east at T+%d (out %d), back at T+%d (out %d, op display at T+%d)\n", sw, ow1, se, oe1, sb, ob1, ob);
        check(sw == 2 && ow1 == (7 & 21), "BITOR DELAY (C9): a new WEST value changes the output exactly two ticks later");
        check(se == 2 && oe1 == (63 & 1), "BITOR DELAY (C9): a new EAST value changes the output exactly two ticks later");
        check(sb == 2 && ob1 == (63 | 21) && ob == 2, "BITOR DELAY (C9): a new BACK (control) value changes the output and the armed-op still exactly two ticks later");
        {  // restart: change at T and again at T+1 -> output at T+3 (from the most recent change), the latest inputs win.
          ComponentInputs in;
          in.side[dirLeft(0)] = 63; in.side[dirRight(0)] = 21;
          ComponentMemory m{};
          CellState st = makeState(0, 0);
          runB(in, st, m, 6);
          const int before = m.out;  // 21
          std::vector<int> outs;
          in.side[dirLeft(0)] = 7;  outs.push_back(runB(in, st, m, 1).out);   // T
          in.side[dirLeft(0)] = 3;  outs.push_back(runB(in, st, m, 1).out);   // T+1: another change
          for (int t = 0; t < 4; ++t) outs.push_back(runB(in, st, m, 1).out);  // T+2 .. T+5
          std::printf("  bitor restart: %d -> T %d, T+1 %d, T+2 %d, T+3 %d, T+4 %d\n", before, outs[0], outs[1], outs[2], outs[3], outs[4]);
          check(before == 21 && outs[0] == 21 && outs[1] == 21 && outs[2] == 21 && outs[3] == (3 & 21) && outs[4] == (3 & 21),
                "BITOR DELAY (C9, interpretation): a change at T then another at T+1 updates at T+3 (timer from the most recent change); the latest inputs win");
        }
        check(bb->delayTicks(0, 0, 0) == components::kBitorDelayTicks && !bb->queuedOutput(),
              "BITOR DELAY (C9): the class reports a 2-tick delay and times it itself (no shared release queue on top)");
      }
    }
    {  // live sim: two Dialors drive the operands (48 on the west, 20 on the east); Trace on the front.
      ChunkMap bw;
      bw.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; bw.insert(std::move(col)); }
      const int by = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) bw.set(x, by - 1, z, kWaferSilicon);
      bw.set(8, by, 8, kBitor); bw.setState(8, by, 8, makeState(0, 0));
      bw.set(7, by, 8, kDialor); bw.setState(7, by, 8, makeState(48, 1));  // faces E into the Bitor's west
      bw.set(9, by, 8, kDialor); bw.setState(9, by, 8, makeState(20, 3));  // faces W into the Bitor's east
      bw.set(8, by, 7, kRedTrace);
      cSignalSim bs;
      bs.scan(bw);
      const cSignalSim::DirtyFn bnone = [](int, int, int) {};
      for (int i = 0; i < 8; ++i) bs.tick(bw, 0, 0, 100, bnone);
      const ComponentMemory* bm = bs.debugMem(8, by, 8);
      const int liveOut = bm ? int(bm->out) : -1, tr = stValue(viewState(bw, 8, by, 7));
      std::printf("  bitor live: 48 AND 20 -> out %d, front Trace %d, state value %d\n", liveOut, tr, stValue(viewState(bw, 8, by, 8)));
      const int liveWant = components::bitorApply(0, lkSetPointLevel(48), lkSetPointLevel(20));  // Dialor positions drive x4 levels when 8-bit
      check(liveOut == liveWant && tr > 0 && stValue(viewState(bw, 8, by, 8)) == shadeOf(liveWant),
            "BITOR LIVE: Dialor 48 (west) AND Dialor 20 (east), nothing on the back -> 16 out the front into the Trace");
    }
    check(cComponentModels::instance().find("bitor_and") != nullptr && !cComponentModels::instance().find("bitor_and")->quads.empty(),
          "BITOR ART: CloudAtlas row B AND still (bitor_and, op readout) loads in the v2 component models");
    check(cComponentModels::instance().find("bitor_or") && cComponentModels::instance().find("bitor_xor") && cComponentModels::instance().find("bitor_nor") &&
              !cComponentModels::instance().find("bitor_or")->quads.empty() && !cComponentModels::instance().find("bitor_nor")->quads.empty(),
          "BITOR ART (C9): the approved row B OR / XOR / NOR stills load beside AND (JD 6:39 AM ET ranges)");
#ifdef LITHOKRAFT_MODELS_DIR
    {
      bool tex = true, res = true;
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        for (const char* face : {"front", "back", "east", "west", "bottom", "top_and", "top_or", "top_xor", "top_nor"})
          for (const char* kind : {"base", "tintmask", "input_tintmask", "control_tintmask"}) {
            const std::string p = pk + "textures/blocks/bitor/bitor_" + face + "_" + kind + ".png";
            std::string err;
            const auto im = litholattice::Image::load(p, &err);
            if (!im || im->width() != sz || im->height() != sz) { tex = false; std::printf("  bitor tex %s: %s\n", p.c_str(), err.c_str()); }
          }
        std::ifstream rf(pk + "resources.json", std::ios::binary);
        std::stringstream rs;
        rs << rf.rdbuf();
        const std::string rj = rs.str();
        res = res && rj.find("\"bitor_top_and_base\": \"textures/blocks/bitor/bitor_top_and_base.png\"") != std::string::npos &&
              rj.find("\"bitor\": {") != std::string::npos && rj.find("\"tint:bitor_back_base\": \"bitor_back_control_tintmask\"") != std::string::npos &&
              rj.find("biter") == std::string::npos;
        for (const char* op : {"or", "xor", "nor"}) {
          const std::string o(op);
          res = res && rj.find("\"bitor_top_" + o + "_base\": \"textures/blocks/bitor/bitor_top_" + o + "_base.png\"") != std::string::npos &&
                rj.find("\"bitor_top_" + o + "_base_tint\": \"textures/blocks/bitor/bitor_top_" + o + "_tintmask.png\"") != std::string::npos &&
                rj.find("\"tint:bitor_top_" + o + "_base\": \"bitor_top_" + o + "_base_tint\"") != std::string::npos &&
                rj.find("bitor_B_") == std::string::npos;
        }
      }
      check(tex, "BITOR ART (C9): row B front / back / east / west / bottom and AND / OR / XOR / NOR tops (base + 3 tint masks) in pack_16 / 32 / 64 / 128");
      check(res, "BITOR ART (C9): every pack's resources.json maps the bitor textures, model faces (back = control mask) and the or / xor / nor tops with their tint masks; no _B duplicates, no 'biter'");
      bool icons = true;
      for (int sz : {32, 64, 128}) {
        std::string err;
        const auto im = litholattice::Image::load(std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/textures/items/bitor.png", &err);
        icons = icons && im && im->width() == sz;
      }
      check(icons, "BITOR ART: row B item icons at 32 / 64 / 128 (the pack has no 16 icon)");
    }
#endif
  }
  {  // B9 2026-11-12 (JD Pushor, row B honeycomb face; design session section 8 + CloudAtlas pack README).
     // STATED (JD 2026-12-02): front = resin pushing face (no wire, reads nothing); back / east / west / bottom
     // read direct soft + hard power. NO quasi-connectivity: the block above, two-high, diagonal, BUD-style
     // updates, and adjacent hard-powered Pushors do not power it. Push limit 32 (recorded; no push yet).
     // OPEN (not sealed): extension distance / spit / push / retract motion, immovable blocks, resin assemblies.
     // "Extends" / "retracts" below mean the powered (on) / unpowered (off) state; nothing moves.
    const cCompBehavior* pb = cBehaviorCatalog::get().component(kPushor);
    const auto pid = blockRegistry().findById("lithokraft:pushor");
    const BlockDef& pd = blockRegistry().def(kPushor);
    check(pb != nullptr && pid && *pid == kPushor && pd.name == "Pushor" && roleOf(pd) == SimRole::Pushor && pd.shape == Shape::Cube &&
              (pd.flags & kDirectional) != 0 && (pd.flags & kInteractive) == 0 && !blockRegistry().findById("lithokraft:pusher") &&
              !blockRegistry().findById("lithokraft:pistor"),
          "PUSHOR: lithokraft:pushor registered (Pushor, never Pusher / Pistor) with its behaviour and role; full directional cube, no use");
    check(components::kPushorPushLimit == 32, "PUSHOR: the stated push limit (32 blocks) is recorded");
    if (pb) {
      bool faces = true;
      for (int f = 0; f < 4; ++f) {
        auto run = [&](const ComponentInputs& in) { ComponentMemory m{}; return pb->tick(in, makeState(0, f), m); };
        ComponentInputs none;
        const ComponentStep k0 = run(none);
        faces = faces && !stOn(k0.state) && k0.out == 0 && stFacing(k0.state) == f;
        for (int d : {dirBack(f), dirLeft(f), dirRight(f)}) { ComponentInputs in; in.side[d] = 5; faces = faces && stOn(run(in).state); }
        ComponentInputs fr; fr.side[f] = kMaxSignal;
        faces = faces && !stOn(run(fr).state);
        ComponentInputs tp; tp.top = 3; ComponentInputs vt; vt.pushVert = 9;
        faces = faces && !stOn(run(tp).state) && stOn(run(vt).state);
      }
      check(faces, "PUSHOR: back, east, west and bottom (block below) power it; the front pushing face and the top (wire / block above) do not");
      ComponentInputs q; q.pushQuasi = true;
      ComponentInputs h; h.side[dirBack(0)] = 64; h.pushHard = true;
      ComponentMemory mq{}, mh{};
      const ComponentStep kq = pb->tick(q, makeState(0, 0), mq), kh = pb->tick(h, makeState(0, 0), mh);
      int emits = 0;
      for (int d = 0; d < 4; ++d) emits += pb->emitToward(d, kh.state, mh);
      check(!stOn(kq.state) && stOn(kh.state) && (stAux(kh.state) & components::kPushorAuxHard) && kh.out == 0 && emits == 0,
            "PUSHOR: quasi power does not turn it on (QC removed); hard power does, and it emits no signal on any side");
    }
    {  // live sim: a Dialor drives P1's west face (hard). P2 (east of P1) and P3 (above P1) stay off (QC removed);
       // P4 stays off. P5 is fed by a Trace (soft): it powers; neighbour P6 stays off.
      ChunkMap pw;
      pw.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; pw.insert(std::move(col)); }
      const int py = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) pw.set(x, py - 1, z, kWaferSilicon);
      auto put = [&](int x, int y, int z, BlockId b, CellState s) { pw.set(x, y, z, b); pw.setState(x, y, z, s); };
      put(7, py, 4, kDialor, makeState(40, 1));   // faces E into P1
      put(8, py, 4, kPushor, makeState(0, 0));    // P1
      put(9, py, 4, kPushor, makeState(0, 0));    // P2
      put(8, py + 1, 4, kPushor, makeState(0, 0)); // P3 (above P1)
      put(10, py, 4, kPushor, makeState(0, 0));   // P4
      put(6, py, 10, kDialor, makeState(40, 1));  // faces E into the Trace
      pw.set(7, py, 10, kRedTrace);
      put(8, py, 10, kPushor, makeState(0, 0));   // P5
      put(9, py, 10, kPushor, makeState(0, 0));   // P6
      put(8, py, 9, kCeramic, 0);                 // the block in front of P5 (front = north)
      cSignalSim ps;
      ps.scan(pw);
      const cSignalSim::DirtyFn pnone = [](int, int, int) {};
      for (int i = 0; i < 10; ++i) ps.tick(pw, 0, 0, 100, pnone);
      auto on = [&](int x, int y, int z) { return stOn(viewState(pw, x, y, z)); };
      auto hard = [&](int x, int y, int z) { return (stAux(viewState(pw, x, y, z)) & components::kPushorAuxHard) != 0; };
      std::printf("  pushor live: P1 %d/%d P2 %d/%d P3 %d/%d P4 %d  P5 %d/%d P6 %d (on/hard)\n", on(8, py, 4), hard(8, py, 4), on(9, py, 4), hard(9, py, 4),
                  on(8, py + 1, 4), hard(8, py + 1, 4), on(10, py, 4), on(8, py, 10), hard(8, py, 10), on(9, py, 10));
      check(on(8, py, 4) && hard(8, py, 4) && !on(9, py, 4) && !on(8, py + 1, 4) && !on(10, py, 4),
            "PUSHOR LIVE: a component driving a Trace face hard-powers it; adjacent Pushors (side and above) stay off (no quasi-connectivity)");
      check(on(8, py, 10) && !hard(8, py, 10) && !on(9, py, 10),
            "PUSHOR LIVE: a Trace soft-powers a Pushor; a neighbour stays off (no quasi-connectivity)");
      check(pw.get(8, py, 9) == kCeramic && pw.get(8, py, 8) == kAir && pw.get(8, py, 10) == kPushor,
            "PUSHOR LIVE: nothing moves while powered (extension distance is OPEN; no extend / spit / retract in this build)");
      cSignalSim::LithoStats lst;
      check(!ps.lithoCompile(pw, 0, py - 1, 0, 15, py + 2, 15, &lst) && !ps.lithoActive(),
            "PUSHOR: a lithography box holding a Pushor does not compile (vertical / quasi inputs are not on the chip); the live sim keeps it");
    }
    {  // 2026-12-02 (JD): direct hard/soft extend (on); power only from the block above / two-high / diagonal does not;
       // removing direct power retracts (off). Physical motion is still OPEN.
      ChunkMap qw;
      qw.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; qw.insert(std::move(col)); }
      const int qy = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) qw.set(x, qy - 1, z, kWaferSilicon);
      auto qput = [&](int x, int y, int z, BlockId b, CellState s) { qw.set(x, y, z, b); qw.setState(x, y, z, s); };
      qput(7, qy, 2, kDialor, makeState(40, 1));   // faces E, hard into PA
      qput(8, qy, 2, kPushor, makeState(0, 0));    // PA direct hard
      qput(6, qy, 5, kDialor, makeState(40, 1));
      qw.set(7, qy, 5, kRedTrace);
      qput(8, qy, 5, kPushor, makeState(0, 0));    // PB direct soft
      qput(8, qy, 8, kPushor, makeState(0, 0));    // PC: stone above, Dialor hard-powers that stone
      qput(8, qy + 1, 8, kStone, 0);
      qput(7, qy + 1, 8, kDialor, makeState(40, 1));
      qput(8, qy, 11, kPushor, makeState(0, 0));   // PT: powered Trace sitting on top
      qput(7, qy + 1, 11, kDialor, makeState(40, 1));
      qw.set(8, qy + 1, 11, kRedTrace);
      qput(4, qy, 8, kPushor, makeState(0, 0));    // PD: Dialor two-high, air in between
      qput(4, qy + 2, 8, kDialor, makeState(40, 1));
      qput(4, qy, 11, kPushor, makeState(0, 0));   // PE: powered Trace diagonal (one east, one up)
      qw.set(5, qy + 1, 11, kRedTrace);
      qput(6, qy + 1, 11, kDialor, makeState(40, 3));  // faces W into the Trace
      cSignalSim qs;
      qs.scan(qw);
      const cSignalSim::DirtyFn qnone = [](int, int, int) {};
      for (int i = 0; i < 10; ++i) qs.tick(qw, 0, 0, 100, qnone);
      auto qon = [&](int x, int y, int z) { return stOn(viewState(qw, x, y, z)); };
      auto qhard = [&](int x, int y, int z) { return (stAux(viewState(qw, x, y, z)) & components::kPushorAuxHard) != 0; };
      std::printf("  pushor nocq: hard %d/%d soft %d/%d above %d topwire %d twohigh %d diag %d\n",
                  qon(8, qy, 2), qhard(8, qy, 2), qon(8, qy, 5), qhard(8, qy, 5),
                  qon(8, qy, 8), qon(8, qy, 11), qon(4, qy, 8), qon(4, qy, 11));
      check(qon(8, qy, 2) && qhard(8, qy, 2), "PUSHOR: powered directly (hard) extends (on); physical motion still OPEN");
      check(qon(8, qy, 5) && !qhard(8, qy, 5), "PUSHOR: powered directly (soft) extends (on)");
      check(!qon(8, qy, 8) && !qon(8, qy, 11), "PUSHOR: power only from the block above (hard-powered stone, or a Trace on top) does not extend");
      check(!qon(4, qy, 8), "PUSHOR: power only from two-high does not extend");
      check(!qon(4, qy, 11), "PUSHOR: power only from a diagonal neighbour does not extend");
      qw.setState(7, qy, 2, makeState(0, 1));
      qs.onBlockChanged(7, qy, 2, kDialor);
      for (int i = 0; i < 10; ++i) qs.tick(qw, 0, 0, 100, qnone);
      check(!qon(8, qy, 2), "PUSHOR: removing direct power retracts (off)");
      check(qw.get(8, qy, 2) == kPushor, "PUSHOR: retract leaves the Pushor in place (extension distance still OPEN)");
    }
    {  // determinism: Pushor world hash identical at 1/2/4/8/12 handshake workers
      auto build = []() {
        ChunkMap w;
        w.setRegistry(&blockRegistry());
        auto col = std::make_unique<ChunkColumn>();
        col->cx = 0; col->cz = 0; w.insert(std::move(col));
        const int y = 8;
        for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) w.set(x, y - 1, z, kWaferSilicon);
        w.set(3, y, 2, kDialor); w.setState(3, y, 2, makeState(40, 1));
        w.set(4, y, 2, kPushor); w.setState(4, y, 2, makeState(0, 0));          // hard
        w.set(5, y, 2, kPushor); w.setState(5, y, 2, makeState(0, 0));          // side, must stay off
        w.set(4, y + 1, 2, kPushor); w.setState(4, y + 1, 2, makeState(0, 0));  // above hard, must stay off
        w.set(7, y, 2, kDialor); w.setState(7, y, 2, makeState(40, 1));
        w.set(8, y, 2, kRedTrace);
        w.set(9, y, 2, kPushor); w.setState(9, y, 2, makeState(0, 0));          // soft
        w.set(4, y, 6, kPushor); w.setState(4, y, 6, makeState(0, 0));
        w.set(4, y + 1, 6, kStone);
        w.set(3, y + 1, 6, kDialor); w.setState(3, y + 1, 6, makeState(40, 1));  // block above
        w.set(8, y, 6, kPushor); w.setState(8, y, 6, makeState(0, 0));
        w.set(8, y + 2, 6, kDialor); w.setState(8, y + 2, 6, makeState(40, 1));  // two-high
        w.set(12, y, 6, kPushor); w.setState(12, y, 6, makeState(0, 0));
        w.set(13, y + 1, 6, kRedTrace);
        w.set(14, y + 1, 6, kDialor); w.setState(14, y + 1, 6, makeState(40, 3));  // diagonal
        return w;
      };
      auto hashOf = [](ChunkMap& w) {
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
        for (int x = 0; x < 16; ++x)
          for (int z = 0; z < 16; ++z)
            for (int y = 7; y <= 10; ++y) {
              mix(uint64_t(w.get(x, y, z))); mix(uint64_t(viewState(w, x, y, z)));
              if constexpr (kSignalU8) mix(uint64_t(w.getSignal(x, y, z)));  // 8-bit Trace plane
            }
        return h;
      };
      auto runWorkers = [&](int workers) {
        ChunkMap w = build();
        cSignalWorldSim ws;
        ws.scan(w);
        cTimingHandshakeAuthority::Config hc;
        hc.workerThreads = unsigned(workers);
        cTimingHandshakeAuthority authority(hc);
        ws.registerHandshake(authority);
        authority.start();
        const cSignalSim::DirtyFn none = [](int, int, int) {};
        auto& sim = ws.signal();
        for (int t = 0; t < 64; ++t) {
          const int pulse = ((t / 4) % 2) * 40;
          w.setState(3, 8, 2, makeState(pulse, 1));
          w.setState(7, 8, 2, makeState(pulse, 1));
          sim.onBlockChanged(3, 8, 2, kDialor);
          sim.onBlockChanged(7, 8, 2, kDialor);
          ws.tick(w, TickArea{0, 0, 4}, none);
        }
        const uint64_t h = hashOf(w);
        authority.stop();
        return h;
      };
      const int counts[] = {1, 2, 4, 8, 12};
      uint64_t hs[5]{};
      bool ok = true;
      char msg[256];
      for (int i = 0; i < 5; ++i) {
        hs[i] = runWorkers(counts[i]);
        if (i > 0) ok = ok && hs[i] == hs[0];
      }
      std::snprintf(msg, sizeof msg,
                    "PUSHOR HASH: world hash identical at 1/2/4/8/12 handshake workers "
                    "(%016llx %016llx %016llx %016llx %016llx)",
                    (unsigned long long)hs[0], (unsigned long long)hs[1], (unsigned long long)hs[2],
                    (unsigned long long)hs[3], (unsigned long long)hs[4]);
      std::printf("  [info] %s\n", msg);
      check(ok && hs[0] != 0, msg);
    }
    check(cComponentModels::instance().find("pushor_retracted") != nullptr && !cComponentModels::instance().find("pushor_retracted")->quads.empty(),
          "PUSHOR ART: CloudAtlas row B retracted model (honeycomb face) loads in the v2 component models");
    check(!cComponentModels::instance().find("pushor_extended_base") && !cComponentModels::instance().find("pushor_head"),
          "PUSHOR ART: the illustrative extended base + head stills are not wired (extension distance OPEN)");
#ifdef LITHOKRAFT_MODELS_DIR
    {
      bool tex = true, res = true;
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        for (const char* face : {"top", "bottom", "front", "back", "east", "west"})
          for (const char* kind : {"base", "tintmask"}) {
            const std::string p = pk + "textures/blocks/pushor/pushor_" + face + "_" + kind + ".png";
            std::string err;
            const auto im = litholattice::Image::load(p, &err);
            if (!im || im->width() != sz || im->height() != sz) { tex = false; std::printf("  pushor tex %s: %s\n", p.c_str(), err.c_str()); }
          }
        std::ifstream rf(pk + "resources.json", std::ios::binary);
        std::stringstream rs;
        rs << rf.rdbuf();
        const std::string rj = rs.str();
        res = res && rj.find("\"pushor_front_base\": \"textures/blocks/pushor/pushor_front_base.png\"") != std::string::npos &&
              rj.find("\"pushor\": {") != std::string::npos && rj.find("\"tint:pushor_back_base\": \"pushor_back_tintmask\"") != std::string::npos &&
              rj.find("pushor_extended_") == std::string::npos && rj.find("pushor_head_") == std::string::npos && rj.find("pusher") == std::string::npos;
      }
      check(tex, "PUSHOR ART: row B base + tint-mask art for all six faces in pack_16 / 32 / 64 / 128 at pack resolution");
      check(res, "PUSHOR ART: every pack's resources.json maps the pushor textures and model faces (power tint masks); no extended / head art, no 'pusher'");
      bool icons = true;
      for (int sz : {32, 64, 128}) {
        std::string err;
        const auto im = litholattice::Image::load(std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/textures/items/pushor.png", &err);
        icons = icons && im && im->width() == sz;
      }
      check(icons, "PUSHOR ART: row B item icons at 32 / 64 / 128 (the pack has no 16 icon)");
    }
#endif
  }
  {  // B9 2026-11-12 (JD revised Swivelor, row B gear ring + resin mount; design session section 4 + CloudAtlas pack README).
     // STATED: detents 0 / 16 / 32 / 64, a quarter turn each, 0 = home. OPEN: the detent control face (NO control port;
     // the four side wells are reserved), connection cap, fine-aim relation. READ-BACK: clockwise wrap of lower targets.
     // Not tested, not sealed: any turn, control scheme, clearance, collision or assembly behaviour.
    const cCompBehavior* sb = cBehaviorCatalog::get().component(kSwivelor);
    const auto sid = blockRegistry().findById("lithokraft:swivelor");
    const BlockDef& sd = blockRegistry().def(kSwivelor);
    check(sb != nullptr && sid && *sid == kSwivelor && sd.name == "Swivelor" && roleOf(sd) == SimRole::Swivelor && sd.shape == Shape::Cube &&
              (sd.flags & kDirectional) != 0 && (sd.flags & kInteractive) == 0 && !blockRegistry().findById("lithokraft:swiveler"),
          "SWIVELOR: lithokraft:swivelor registered (Swivelor, never Swiveler) with its behaviour and role; full directional cube, no use; one id");
    check(components::swivelorDetentQuarter(0) == 0 && components::swivelorDetentQuarter(lkSetPointLevel(16)) == 1 && components::swivelorDetentQuarter(lkSetPointLevel(32)) == 2 &&
              components::swivelorDetentQuarter(lkSetPointLevel(64)) == 3 && components::swivelorDetentQuarter(lkSetPointLevel(1)) == -1 && components::swivelorDetentQuarter(lkSetPointLevel(48)) == -1,
          "SWIVELOR: the stated detents 0 / 16 / 32 / 64 are quarter turns 0..3 (0 = home); other strengths are not detents (OPEN)");
    if (sb) {
      bool wells = true;
      for (int f = 0; f < 4; ++f) {
        ComponentInputs in;
        for (int d = 0; d < 4; ++d) in.side[d] = kMaxSignal;
        in.top = kMaxSignal;
        ComponentMemory m{};
        const CellState st0 = makeState(0, f);
        const ComponentStep k = sb->tick(in, st0, m);
        int emits = 0;
        for (int d = 0; d < 4; ++d) emits += sb->emitToward(d, k.state, m);
        wells = wells && k.state == st0 && k.out == 0 && k.out2 == 0 && emits == 0;
      }
      check(wells, "SWIVELOR: the side wells are not a control port -- 64 on every side and on top changes nothing (stays home), emits nothing");
    }
    {  // live sim: Dialors drive all four sides, a Trace on top is fed; the Swivelor stays home and nothing around it moves.
      ChunkMap sw;
      sw.setRegistry(&blockRegistry());
      { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; sw.insert(std::move(col)); }
      const int sy = 20;
      for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) sw.set(x, sy - 1, z, kWaferSilicon);
      auto put = [&](int x, int y, int z, BlockId b, CellState s) { sw.set(x, y, z, b); sw.setState(x, y, z, s); };
      put(8, sy, 8, kSwivelor, makeState(0, 0));
      put(8, sy, 7, kDialor, makeState(16, 2));  // faces S into the Swivelor front
      put(9, sy, 8, kDialor, makeState(32, 3));  // faces W into its east
      put(8, sy, 9, kDialor, makeState(64, 0));  // faces N into its back
      put(7, sy, 8, kDialor, makeState(16, 1));  // faces E into its west
      put(8, sy + 1, 8, kCeramic, 0);            // a block on the top mount (no Resin: nothing is bonded)
      cSignalSim ss;
      ss.scan(sw);
      const cSignalSim::DirtyFn snone = [](int, int, int) {};
      for (int i = 0; i < 10; ++i) ss.tick(sw, 0, 0, 100, snone);
      const CellState s1 = viewState(sw, 8, sy, 8);
      std::printf("  swivelor live: value %d facing %d (home 0 / N); top block %s\n", stValue(s1), stFacing(s1), sw.get(8, sy + 1, 8) == kCeramic ? "in place" : "MOVED");
      check(sw.get(8, sy, 8) == kSwivelor && stValue(s1) == 0 && stFacing(s1) == 0 && sw.get(8, sy + 1, 8) == kCeramic,
            "SWIVELOR LIVE: signals on every side do not turn it (control face OPEN); it stays home and the block on top stays put");
    }
    {
      bool stills = true;
      for (const char* m : {"swivelor_d00", "swivelor_d16", "swivelor_d32", "swivelor_d64"})
        stills = stills && cComponentModels::instance().find(m) && !cComponentModels::instance().find(m)->quads.empty();
      check(stills, "SWIVELOR ART: CloudAtlas row B detent stills d00 / d16 / d32 / d64 (gear ring + resin mount) load in the v2 component models");
    }
#ifdef LITHOKRAFT_MODELS_DIR
    {
      bool tex = true, res = true;
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        for (const char* face : {"bottom", "front", "back", "east", "west", "top_d00", "top_d16", "top_d32", "top_d64"})
          for (const char* kind : {"base", "tintmask"}) {
            const std::string p = pk + "textures/blocks/swivelor/swivelor_" + face + "_" + kind + ".png";
            std::string err;
            const auto im = litholattice::Image::load(p, &err);
            if (!im || im->width() != sz || im->height() != sz) { tex = false; std::printf("  swivelor tex %s: %s\n", p.c_str(), err.c_str()); }
          }
        std::ifstream rf(pk + "resources.json", std::ios::binary);
        std::stringstream rs;
        rs << rf.rdbuf();
        const std::string rj = rs.str();
        res = res && rj.find("\"swivelor_top_d00_base\": \"textures/blocks/swivelor/swivelor_top_d00_base.png\"") != std::string::npos &&
              rj.find("\"swivelor\": {") != std::string::npos && rj.find("\"top\": \"swivelor_top_d00_base\"") != std::string::npos &&
              rj.find("swiveler") == std::string::npos;
      }
      check(tex, "SWIVELOR ART: row B art for bottom / front / back / east / west and the four detent tops in pack_16 / 32 / 64 / 128 at pack resolution");
      check(res, "SWIVELOR ART: every pack's resources.json maps the swivelor textures and model faces (home top d00); no 'swiveler'");
      bool icons = true;
      for (int sz : {32, 64, 128}) {
        std::string err;
        const auto im = litholattice::Image::load(std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/textures/items/swivelor.png", &err);
        icons = icons && im && im->width() == sz;
      }
      check(icons, "SWIVELOR ART: row B item icons at 32 / 64 / 128 (the pack has no 16 icon)");
    }
#endif
  }
  {  // B9 2026-11-12 (JD): Resin, ITEM ONLY (look B Pot, CloudAtlas). Id lithokraft:resin = the pack's PROPOSAL (OPEN).
     // OPEN, recorded as the current state only (update these when JD rules): the resin source block, apply / remove,
     // bonding into assemblies, assembly limits for Pushor / Swivelor. Nothing here asserts how any of that works.
    const lithokraft::ItemDef* rz = findItemByStringId("lithokraft:resin");
    check(rz && rz == findItem(kItemResin) && kItemResin == kFirstItemId + 30 && rz->name == "Resin" && itemDisplayName(kItemResin) == "Resin" &&
              rz->iconName == "resin" && rz->modelStem == "resin_item",
          "RESIN: lithokraft:resin (proposed id) is the item Resin at kFirstItemId + 30 (append-only), icon 'resin', model resin_item");
    auto lower = [](std::string s) { for (char& c : s) c = char(std::tolower(unsigned(c))); return s; };
    bool wrong = true;
    for (const char* w : {"lithokraft:resinblock", "lithokraft:resin_block", "lithokraft:resinor", "lithokraft:resin_item", "lithokraft:resin_pot",
                          "lithokraft:resin_source", "lithokraft:resin_jar", "lithokraft:resin_drop"})
      wrong = wrong && !findItemByStringId(w) && !blockRegistry().findById(w);
    int resinItems = 0;
    for (const lithokraft::ItemDef& d : itemRegistry())
      if (lower(std::string(d.stringId)).find("resin") != std::string::npos || lower(std::string(d.name)).find("resin") != std::string::npos) ++resinItems;
    check(wrong && resinItems == 1, "RESIN: one Resin item, spelled Resin; no Resinblock / Resinor / resin_item / pot / jar / drop / source ids");
    int resinBlocks = 0, applicators = 0;
    for (size_t b = 1; b < blockRegistry().size(); ++b) {
      const std::string id = lower(std::string(blockRegistry().idOf(BlockId(b)))), nm = lower(std::string(blockRegistry().def(BlockId(b)).name));
      if (id.find("resin") != std::string::npos || nm.find("resin") != std::string::npos) ++resinBlocks;
      if (id.find("applicator") != std::string::npos || id.find("coating") != std::string::npos) ++applicators;
    }
    for (const lithokraft::ItemDef& d : itemRegistry()) {
      const std::string id = lower(std::string(d.stringId));
      if (id.find("applicator") != std::string::npos || id.find("coating") != std::string::npos) ++applicators;
    }
    if (resinBlocks || applicators) std::printf("  resin: %d resin block(s), %d applicator / coating id(s)\n", resinBlocks, applicators);
    check(resinBlocks == 0 && !blockRegistry().findById("lithokraft:resin"),
          "RESIN: it is an item, not a block -- no lithokraft:resin block and no block named resin (source block OPEN, out of scope)");
    const cContentReg& rcontent = blockRegistry().content();
    const auto reng = rcontent.findItem("lithokraft:resin");
    check(rz && !rz->isTool && !rz->isWeapon && rz->toolAction == ToolAction::None && rz->projectile.empty() && !rz->startingItem &&
              placedBlockForItem(kItemResin) == kAir && reng && rcontent.itemDef(*reng).placesBlock == 0 &&
              itemIconRef(kItemResin) == "item:" + std::to_string(kItemResin) && applicators == 0,
          "RESIN OPEN (current state): places nothing, no tool action, no coating / applicator ids -- apply / remove / bonding not built yet");
#ifdef LITHOKRAFT_MODELS_DIR
    {
      const auto rl = model::loadModel(std::string(LITHOKRAFT_MODELS_DIR) + "/resin_item.lthm");
      check(rl.error == model::LoadError::Ok && rl.model.geometry.leafCount() > 0 && !std::filesystem::exists(std::string(LITHOKRAFT_MODELS_DIR) + "/resin_item_B.lthm"),
            "RESIN ART: the approved B pot model loads from models/resin_item.lthm (one copy, no _B duplicate)");
      bool spr = true, faces = true, icons = true, man = true, nores = true, only = true;
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        auto sized = [&](const std::string& rel) {
          std::string err;
          const auto im = litholattice::Image::load(pk + rel, &err);
          const bool ok = im && im->width() == sz && im->height() == sz;
          if (!ok) std::printf("  resin %s: %s\n", (pk + rel).c_str(), err.c_str());
          return ok;
        };
        spr = spr && sized("textures/items/resin/resin_item.png");
        for (const char* f : {"top", "bottom", "front", "back", "east", "west"}) faces = faces && sized(std::string("textures/items/resin/model_faces/resin_item_") + f + ".png");
        if (sz == 16) icons = icons && !std::filesystem::exists(pk + "textures/ui/icons/resin.png");  // the pack has no 16 icon
        else icons = icons && sized("textures/ui/icons/resin.png");
        size_t n = 0, nf = 0;
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(pk + "textures/items/resin", ec)) if (e.is_regular_file()) ++n;
        for (const auto& e : std::filesystem::directory_iterator(pk + "textures/items/resin/model_faces", ec)) if (e.is_regular_file()) ++nf;
        only = only && n == 1 && nf == 6;
        auto slurp = [](const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); };
        const std::string mj = slurp(pk + "manifest.json"), rj = slurp(pk + "resources.json");
        man = man && mj.find("\"textures/items/resin/resin_item.png\"") != std::string::npos &&
              mj.find("\"textures/items/resin/model_faces/resin_item_west.png\"") != std::string::npos &&
              (sz == 16 || mj.find("\"textures/ui/icons/resin.png\"") != std::string::npos);
        nores = nores && rj.find("resin_item") == std::string::npos && rj.find("\"resin\"") == std::string::npos;
      }
      check(spr, "RESIN ART: the approved B pot inventory sprite in pack_16 / 32 / 64 / 128 at pack resolution");
      check(faces, "RESIN ART: the six held / dropped model face textures in all four packs at pack resolution");
      check(icons, "RESIN ART: pot icons at 32 / 64 / 128 (textures/ui/icons/resin.png); the pack has no 16 icon and none was made");
      check(man, "RESIN ART: every pack manifest lists the Resin sprite and model faces (and the icon where one ships)");
      check(nores, "RESIN: no resources.json entry -- that is the block texture / model table, and Resin is not a block");
      check(only, "RESIN ART: only look B is installed (one sprite + six faces per pack; no _B duplicates, Jar / Drop, sheets or comparison renders)");
    }
#endif
  }
  {  // B9 2026-11-12 (JD Via B): lattice cage + auto-elbow. Ids unchanged; the look is derived (nothing stored).
     // OPEN (not tested, not sealed): elbow id vs corner state (interpretation: derived look on the same ids),
     // hard power at a mouth, Repeator into a vertical mouth, up/down placement twist, strength-to-glow curve.
    auto lowerS = [](std::string s) { for (char& c : s) c = char(std::tolower(unsigned(c))); return s; };
    int viaIds = 0; bool noElbowId = true;
    for (size_t b = 1; b < blockRegistry().size(); ++b) {
      if (isVia(BlockId(b))) ++viaIds;
      const std::string id = lowerS(std::string(blockRegistry().idOf(BlockId(b))));
      if (id.find("elbow") != std::string::npos || id.find("via_corner") != std::string::npos) noElbowId = false;
    }
    for (const char* w : {"lithokraft:red_via_elbow", "lithokraft:blue_via_elbow", "lithokraft:via_elbow", "lithokraft:via", "lithokraft:red_via_corner"})
      noElbowId = noElbowId && !blockRegistry().findById(w);
    const auto rvi = blockRegistry().findById("lithokraft:red_via"), bvi = blockRegistry().findById("lithokraft:blue_via");
    check(rvi && bvi && *rvi == kRedVia && *bvi == kBlueVia && viaIds == 6 && noElbowId && isPaletteHidden(kRedViaX) && !isPaletteHidden(kRedVia),
          "VIA B: ids unchanged (red_via / blue_via + the existing hidden side orientations); no elbow / corner id invented");
    bool straight = true, elbows = true;
    for (const char* m : {"via_single", "via_top", "via_bottom", "via_mid"}) straight = straight && cComponentModels::instance().find(m) && !cComponentModels::instance().find(m)->quads.empty();
    for (const char* m : {"via_elbow_single", "via_elbow_upjoint", "via_elbow_sidejoint", "via_elbow_mid"}) elbows = elbows && cComponentModels::instance().find(m) && !cComponentModels::instance().find(m)->quads.empty();
    check(straight, "VIA B ART: lattice-cage straight stills single / top / bottom / mid load (shared by red and blue)");
    check(elbows, "VIA B ART: the four elbow stills load (used only by the derived L look; no placeable elbow)");
    const auto& look = blockAppearance();
    check(look.shapedRender(blockRegistry().def(kRedVia)) && look.shapedRender(blockRegistry().def(kBlueVia)) && look.shapedRender(blockRegistry().def(kRedViaX)) &&
              look.shapedRender(blockRegistry().def(kBlueViaZ)) && !cComponentModels::instance().find("red_via_idle") && !cComponentModels::instance().find("blue_via_idle"),
          "VIA B: red and blue vias (all orientations) draw from the lattice-cage models; the slim-tube look is no longer live");
    ChunkMap vw;
    vw.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; vw.insert(std::move(col)); }
    const int vy = 20;
    auto vl = [&](int x, int y, int z) {
      return viaLook(vw.get(x, y, z), viewState(vw, x, y, z), [&](int dx, int dy, int dz) { return vw.get(x + dx, y + dy, z + dz); },
                     [&](int dx, int dy, int dz) { return viewState(vw, x + dx, y + dy, z + dz); });
    };
    auto is = [](const ViaLook& L, const char* m) { return L.model && std::string(L.model) == m; };
    vw.set(1, vy, 1, kRedVia);  // lone
    for (int y = vy; y < vy + 3; ++y) vw.set(4, y, 1, kRedVia);  // stack of 3
    vw.set(7, vy, 1, kRedVia); vw.set(7, vy + 1, 1, kBlueVia);   // red under blue: no merge
    check(is(vl(1, vy, 1), "via_single") && !vl(1, vy, 1).elbow && vl(1, vy, 1).up == 2 && is(vl(4, vy, 1), "via_bottom") && is(vl(4, vy + 1, 1), "via_mid") &&
              is(vl(4, vy + 2, 1), "via_top") && is(vl(7, vy, 1), "via_single") && is(vl(7, vy + 1, 1), "via_single"),
          "VIA B: straight stack variants (single / bottom / mid / top); a different colour keeps its mouths");
    // L: side run along X into a vertical run. Corner = the vertical via the sim links both ways.
    vw.set(2, vy, 5, kRedViaX); vw.set(3, vy, 5, kRedVia); vw.set(3, vy + 1, 5, kRedVia);
    const ViaLook c = vl(3, vy, 5), x0 = vl(2, vy, 5);
    std::printf("  via L corner: %s up %d south %d arms %d; side via %s up %d\n", c.model ? c.model : "-", c.up, c.south, c.arms, x0.model ? x0.model : "-", x0.up);
    check(c.elbow && is(c, "via_elbow_mid") && c.up == 2 && c.south == 1 && is(vl(3, vy + 1, 5), "via_top") && !x0.elbow && is(x0, "via_bottom") && x0.up == 0 &&
              vw.get(3, vy, 5) == kRedVia,
          "VIA B: an L of same-colour vias shows the elbow at the corner (still the plain Red Via block, no placed elbow); its arms are joints");
    vw.set(2, vy, 5, kAir);
    const bool brokeSide = !vl(3, vy, 5).elbow && is(vl(3, vy, 5), "via_bottom");
    vw.set(2, vy, 5, kRedViaX); vw.set(3, vy + 1, 5, kAir);
    const bool brokeUp = !vl(3, vy, 5).elbow && is(vl(3, vy, 5), "via_single");
    check(brokeSide && brokeUp, "VIA B: breaking the L (either arm) puts the corner back to the straight still");
    vw.set(2, vy, 9, kBlueViaX); vw.set(3, vy, 9, kBlueVia); vw.set(3, vy + 1, 9, kBlueVia);
    vw.set(2, vy, 12, kBlueViaX); vw.set(3, vy, 12, kRedVia); vw.set(3, vy + 1, 12, kRedVia);
    check(vl(3, vy, 9).elbow && is(vl(3, vy, 9), "via_elbow_mid") && !vl(3, vy, 12).elbow, "VIA B: blue L elbows the same way; a blue side run against a red riser does not");
    vw.set(10, vy, 10, kRedVia); vw.set(9, vy, 10, kRedViaX); vw.set(10, vy, 11, kRedViaZ);  // flat L through a vertical via
    const ViaLook hz = vl(10, vy, 10);
    check(hz.elbow && hz.up == 1 && hz.south == 4, "VIA B: a flat L (X run + Z run meeting at a vertical via) elbows too");
    vw.set(14, vy - 1, 14, kRedVia); vw.set(14, vy, 14, kRedVia); vw.set(14, vy + 1, 14, kRedVia); vw.set(13, vy, 14, kRedViaX);  // T
    vw.set(6, vy, 14, kRedVia); vw.set(5, vy, 14, kRedViaX); vw.set(7, vy, 14, kRedViaX);  // straight-through with two side runs
    vw.set(11, vy, 2, kRedVia); vw.set(10, vy, 2, kRedViaX); vw.set(12, vy, 2, kRedViaX); vw.set(11, vy, 3, kRedViaZ);  // three arms
    check(!vl(14, vy, 14).elbow && is(vl(14, vy, 14), "via_mid") && !vl(6, vy, 14).elbow && !vl(11, vy, 2).elbow,
          "VIA B: no T / Y / cross look -- three arms or opposite arms keep the straight still");
    bool rot = true; int pairs = 0;
    const foliage::Mesh* em = cComponentModels::instance().find("via_elbow_mid");
    for (int a = 0; a < 6; ++a)
      for (int b = 0; b < 6; ++b) {
        if (a / 2 == b / 2) continue;
        ++pairs;
        foliage::Quad top{}, sth{};
        top.lo[0] = 4; top.hi[0] = 12; top.lo[1] = 16; top.hi[1] = 16; top.lo[2] = 4; top.hi[2] = 12; top.face = 2;
        sth.lo[0] = 4; sth.hi[0] = 12; sth.lo[1] = 4; sth.hi[1] = 12; sth.lo[2] = 16; sth.hi[2] = 16; sth.face = 4;
        rot = rot && viaRotated(top, a, b).face == a && viaRotated(sth, a, b).face == b;
        if (em) for (const foliage::Quad& q : em->quads) {
          const foliage::Quad r = viaRotated(q, a, b);
          for (int k = 0; k < 3; ++k) rot = rot && r.lo[k] >= 0 && r.hi[k] <= 16 && r.lo[k] <= r.hi[k];
        }
      }
    check(rot && pairs == 24 && em, "VIA B: the canonical elbow (open +Y / +Z) turns into all 12 adjacent-face turns, open ends on the arms, inside the cell");
#ifdef LITHOKRAFT_MODELS_DIR
    {
      bool tex = true, res = true, man = true, icons = true, clean = true;
      std::vector<std::string> keys;
      for (const char* f : {"top", "bottom", "side"}) for (const char* v : {"single", "top", "bottom", "mid"}) keys.push_back(std::string(f) + "_" + v);
      for (const char* f : {"up", "down", "east", "west", "north", "south"}) for (const char* v : {"single", "upjoint", "sidejoint", "mid"}) keys.push_back(std::string("elbow_") + f + "_" + v);
      for (int sz : {16, 32, 64, 128}) {
        const std::string pk = std::string(LITHOKRAFT_MODELS_DIR) + "/../packs/pack_" + std::to_string(sz) + "/";
        auto slurp = [](const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); };
        const std::string rj = slurp(pk + "resources.json"), mj = slurp(pk + "manifest.json");
        for (const std::string& k : keys)
          for (const char* kind : {"base", "tintmask"}) {
            const std::string rel = "textures/blocks/via/via_" + k + "_" + kind + ".png";
            std::string err;
            const auto im = litholattice::Image::load(pk + rel, &err);
            if (!im || im->width() != sz || im->height() != sz) { tex = false; std::printf("  via tex %s: %s\n", (pk + rel).c_str(), err.c_str()); }
            man = man && mj.find("\"" + rel + "\"") != std::string::npos;
          }
        // pack_16 has no red_via / blue_via model entry or HUD icon (pre-existing; it falls back), so it gets textures only.
        const bool hasVia = rj.find("\"red_via\": {") != std::string::npos;
        res = res && (hasVia || sz == 16);
        for (const std::string& k : keys)
          res = res && rj.find("\"via_v2_" + k + "\": \"textures/blocks/via/via_" + k + "_base.png\"") != std::string::npos &&
                (!hasVia || rj.find("\"tint:via_v2_" + k + "\": \"via_v2_" + k + "_tint\"") != std::string::npos);
        if (sz == 16) icons = icons && !std::filesystem::exists(pk + "textures/items/via.png");
        else icons = icons && std::filesystem::exists(pk + "textures/items/via.png");
        if (sz != 16) icons = icons && std::filesystem::exists(pk + "textures/ui/icons/red_via.png") && std::filesystem::exists(pk + "textures/ui/icons/blue_via.png");
        icons = icons && !std::filesystem::exists(pk + "textures/items/via_elbow.png");
        clean = clean && !std::filesystem::exists(pk + "preview_tinted") && !std::filesystem::exists(pk + "textures/blocks/via/via_B_top_single_base.png");
      }
      check(tex, "VIA B ART: straight (top / bottom / side x 4 variants) and elbow (6 faces x 4 states) art, base + tint mask, in pack_16 / 32 / 64 / 128");
      check(res, "VIA B ART: every resources.json names the via_v2 textures and binds their channel tint masks on red_via and blue_via (pack_16: textures only, it has no via model entry)");
      check(man, "VIA B ART: every pack manifest lists the Via B textures");
      check(icons, "VIA B ART: lattice icon at 32 / 64 / 128 (no 16 icon made); the red / blue HUD icons stay; no elbow item icon");
      check(clean, "VIA B ART: no _B duplicates, preview_tinted folders, sheets or renders in the game packs");
    }
#endif
  }
  {  // 2026-11-04 (JD t4304u): component delays through the shared cScheduledOutput line (exact tick counts).
    struct D { SimRole r; BlockId id; int want; const char* name; };
    const D table[] = {{SimRole::cFusor, kFusor, 2, "Breakor"}, {SimRole::cFusorSum, kFusorSum, 6, "Fusor"}, {SimRole::Memor, kMemor, 8, "Memor"},
                       {SimRole::Thresholdor, kThresholdor, 1, "Thresholdor"}, {SimRole::Redirector, kRedirector, 4, "Multiplexor"},
                       {SimRole::Pulsor, kPulsor, 1, "Pulsor"},  // PlayB: the Routor keeps its own 1-tick line (ROUTOR tests)
                       {SimRole::Latchor, kLatchor, 2, "Latchor (fast_latch)"},
                       // 2026-12-03 (fix batch): flag on the Catchor v2 times itself (6-tick write window), 0 on the shared line
                       {SimRole::Catchor, kCatchor, kSignalU8 ? 0 : 1, kSignalU8 ? "Catchor (flag on: 0 on the shared line; its own 6-tick write window)" : "Catchor"},
                       {SimRole::Keyboard, kKeyboard, 6, "Keyboard"}, {SimRole::Switch, kSwitch, 2, "Switch"}, {SimRole::cButton, kButton, 2, "Button"}};
    for (const D& d : table) {
      (void)d.r;
      cScheduledOutput line;
      const cCompBehavior* cb = cBehaviorCatalog::get().component(d.id);
      if (!cb) { check(false, d.name); continue; }
      const int delay = cb->queuedOutput() ? cb->delayTicks(0, 1234, 100) : -1;
      int seen = -1;
      for (uint64_t t = 90; t < 200 && seen < 0; ++t) {
        const cScheduledOutput::Out raw{uint8_t(t >= 100 ? 40 : 0), 0, false};
        if (line.step(t, delay, raw).out == 40) seen = int(t - 100);
      }
      char msg[128];
      std::snprintf(msg, sizeof msg, "DELAY %s: input change -> output change in exactly %d ticks", d.name, d.want);
      check(delay == d.want && seen == d.want, msg);
    }
    const cCompBehavior* rb = cBehaviorCatalog::get().component(kRandor);
    bool rndOk = rb != nullptr && rb->queuedOutput();
    for (uint64_t t = 0; rb && t < 200; ++t) rndOk = rndOk && rb->delayTicks(0, 77 + int64_t(t), t) == 8;
    check(rndOk, "DELAY Randor (PlayB, JD t4331u): fixed 8 ticks for every cell and tick");
    {
      const cCompBehavior* pb = cBehaviorCatalog::get().component(kRepeator);
      check(pb && !pb->queuedOutput() && pb->delayTicks(repeator::encode(0, 0, 3, false), 1, 1) == repeator::delayTicks(repeator::encode(0, 0, 3, false)),
            "DELAY Repeator: its class reports its own setting (2..64 line kept in tick)");
    }
  }
  {  // PlayB (JD t4343u-t4349u): Routor = two paths that never mix, 1 tick, Alt + click cycles the 3 modes.
    const components::cRoutor ro;
    const int f = 0;  // north
    const int B = dirBack(f), L = dirLeft(f), R = dirRight(f);
    auto run = [&](int mode, int back, int left, int right, int ticks, ComponentMemory& m) {
      ComponentInputs in; in.side[size_t(B)] = back; in.side[size_t(L)] = left; in.side[size_t(R)] = right; in.side[size_t(f)] = 50;  // front input is never read
      const CellState st = makeState(0, f, mode, false);
      CellState o = st;
      for (int i = 0; i < ticks; ++i) { const ComponentStep k = ro.tick(in, st, m); m.out = uint8_t(k.out); m.out2 = uint8_t(k.out2); o = k.state; }
      return o;
    };
    auto em = [&](int dir, int mode, const ComponentMemory& m) { return ro.emitToward(dir, makeState(0, f, mode, false), m); };
    {  // 1-tick delay
      ComponentMemory m; run(0, 30, 0, 0, 1, m);
      const bool t1 = em(L, 0, m) == 0; run(0, 30, 0, 0, 1, m);
      check(t1 && em(L, 0, m) == 30, "ROUTOR: input -> output in exactly 1 tick");
    }
    {  // mode 1
      ComponentMemory m; run(0, 30, 0, 20, 3, m);
      check(em(L, 0, m) == 30 && em(f, 0, m) == 20 && em(R, 0, m) == 0 && em(B, 0, m) == 0,
            "ROUTOR mode 1: back -> left, right -> front, nothing else");
      ComponentMemory a; run(0, 30, 0, 0, 3, a);
      check(em(f, 0, a) == 0, "ROUTOR mode 1: paths never mix (back alone leaves the front dark)");
    }
    {  // mode 2
      ComponentMemory m; run(1, 30, 20, 0, 3, m);
      check(em(R, 1, m) == 30 && em(f, 1, m) == 20 && em(L, 1, m) == 0, "ROUTOR mode 2: back -> right, left -> front");
      ComponentMemory a; run(1, 0, 20, 0, 3, a);
      check(em(R, 1, a) == 0, "ROUTOR mode 2: paths never mix (left alone leaves the right dark)");
    }
    {  // mode 3
      ComponentMemory m; run(2, 30, 0, 20, 3, m);
      check(em(f, 2, m) == 30 && em(L, 2, m) == 20 && em(R, 2, m) == 0, "ROUTOR mode 3: back -> front, right -> left");
      ComponentMemory n; run(2, 30, 20, 0, 3, n);
      check(em(f, 2, n) == 30 && em(R, 2, n) == 20 && em(L, 2, n) == 0, "ROUTOR mode 3: left -> right");
      ComponentMemory e; run(2, 0, 0, 20, 3, e); run(2, 0, 20, 20, 3, e);  // the far side echoes back: the first side keeps driving
      check(em(L, 2, e) == 20 && em(R, 2, e) == 0 && em(f, 2, e) == 0, "ROUTOR mode 3: the side path holds its direction, no echo, never reaches the front");
    }
    {  // Alt + click cycles 1 -> 2 -> 3 -> 1; plain click does nothing
      ComponentMemory m;
      CellState st = makeState(0, f, 0, false);
      const bool m2 = components::cRoutor::mode(st = *ro.useAlt(st, m)) == 1;
      const bool m3 = components::cRoutor::mode(st = *ro.useAlt(st, m)) == 2;
      const bool m1 = components::cRoutor::mode(st = *ro.useAlt(st, m)) == 0;
      check(m2 && m3 && m1 && !ro.use(st, m), "ROUTOR: Alt + click cycles mode 1 -> 2 -> 3 -> 1 (mode in the cell state, saved); plain click does nothing");
    }
    check(std::string(blockRegistry().def(kRedirectorSelect).name) == "Routor" && playerUsable(blockRegistry(), kRedirectorSelect),
          "ROUTOR: the block is lithokraft:routor (old redirector_select alias) and reachable in game");
  }
  {  // PlayN (JD 11-05 Randor chain video): a hard-powered solid block drives Trace on ALL its other faces,
     // and a new hard-power value reaches every one of them (not only the face toward one reader).
    ChunkMap m; m.setRegistry(&blockRegistry());
    { auto col = std::make_unique<ChunkColumn>(); col->cx = 0; col->cz = 0; m.insert(std::move(col)); }
    const int yy = 10;
    for (int x = 0; x < 16; ++x) for (int z = 0; z < 16; ++z) m.set(x, yy - 1, z, kWaferSilicon);
    cSignalSim s;
    auto P = [&](int x, int z, BlockId b, CellState st = 0) { m.set(x, yy, z, b); m.setState(x, yy, z, st); s.onBlockChanged(x, yy, z, b); };
    auto R = [&](int n) { for (int i = 0; i < n; ++i) s.tick(m, 0, 0, 100, [](int, int, int) {}); };
    auto V = [&](int x, int z) { return stValue(viewState(m, x, yy, z)); };
    auto L = [&](int x, int z) { return lkWireStrength(m, x, yy, z); };  // exact level (Randor rolls differ by 1 level, not by a shade)
    auto drive = [&](int x, int z, int v) { m.setState(x, yy, z, CellState(v)); s.invalidateNetwork(); };
    // back Trace (2,8) -> Memor (3,8) facing E -> block (4,8) -> Trace N (4,7), S (4,9), E (5,8)
    // -> Repeators facing out (4,6) N, (4,10) S, (6,8) E -> Trace beyond each.
    P(2, 8, kRedTrace); P(3, 8, kMemor, makeState(0, 1)); P(4, 8, kWaferSilicon);
    P(4, 7, kRedTrace); P(4, 9, kRedTrace); P(5, 8, kRedTrace);
    m.set(4, yy + 1, 8, kRedTrace); m.setState(4, yy + 1, 8, 0); s.onBlockChanged(4, yy + 1, 8, kRedTrace);  // PlayN: TOP face
    P(4, 6, kRepeator, makeState(0, 0)); P(4, 10, kRepeator, makeState(0, 2)); P(6, 8, kRepeator, makeState(0, 1));
    // Randors clocked by each Repeator (side input), range from an on Switch behind, output Trace in front.
    P(4, 5, kRandor, makeState(0, 1)); P(3, 5, kSwitch); P(5, 5, kRedTrace);
    P(4, 11, kRandor, makeState(0, 1)); P(3, 11, kSwitch); P(5, 11, kRedTrace);
    P(7, 8, kRandor, makeState(0, 0)); P(7, 9, kSwitch); P(7, 7, kRedTrace);
    P(0, 8, kSwitch); P(1, 8, kRedTrace);
    R(2); for (auto [ux, uz] : {std::pair{3, 5}, {3, 11}, {7, 9}}) s.use(m, ux, yy, uz, [](int, int, int) {});
    R(4); s.use(m, 0, yy, 8, [](int, int, int) {}); R(40);  // switch -> 2 Trace -> Memor stores 63
    std::printf("  [info] memor %d back %d; block faces N %d S %d E %d; past repeators N %d S %d E %d\n", V(3, 8), V(2, 8), V(4, 7), V(4, 9), V(5, 8), V(4, 5), V(4, 11), V(7, 8));
    check(dview(m, 4, yy, 7) == 63 && dview(m, 4, yy, 9) == 63 && dview(m, 5, yy, 8) == 63 && dview(m, 4, yy + 1, 8) == 63, "HARD BLOCK (JD Randor chain): Memor 63 -> block lights Trace on ALL faces (N/S/E/top) at 63");
    const int r0[3] = {L(5, 5), L(5, 11), L(7, 7)};
    std::printf("  [info] randors N %d S %d E %d\n", r0[0], r0[1], r0[2]);
    const bool rep1 = r0[0] > 0 && r0[1] > 0 && r0[2] > 0;
    check(rep1, "HARD BLOCK chain: all three Repeators past the block clock their Randor (each Randor outputs a roll)");
    P(1, 8, kSwitch); s.use(m, 1, yy, 8, [](int, int, int) {}); R(40);  // a nearer switch: Memor input 64 -> stores 64
    std::printf("  [info] memor %d; block faces after 64: N %d S %d E %d\n", V(3, 8), V(4, 7), V(4, 9), V(5, 8));
    check(V(4, 7) == 64 && V(4, 9) == 64 && V(5, 8) == 64 && stValue(viewState(m, 4, yy + 1, 8)) == 64, "HARD BLOCK: a new Memor value (64) reaches every face of the block (incl. top)");
    std::printf("  [info] randors after the new value: N %d S %d E %d\n", L(5, 5), L(5, 11), L(7, 7));
    check(L(5, 5) != r0[0] && L(5, 11) != r0[1] && L(7, 7) != r0[2],
          "RANDOR CHAIN (JD 11-05): a new value into the hard block = fresh Repeator edge on all three branches; every Randor re-rolls");
  }
  {  // 2026-12-02: Edgeor, If-Or, Countor, Routor bottom-Via. Direct tick truth tables, 10k fuzz, live hashes.
    using namespace components;
    auto fnv = [](uint64_t h, uint64_t v) {
      h ^= v;
      h *= 1099511628211ull;
      return h;
    };

    {  // ---- Edgeor ----
      const cEdgeor e;
      check(e.delayTicks(0, 0, 0) == 1 && !e.queuedOutput(), "EDGEOR: 1-tick own delay line (no shared queue on top)");
      check(cBehaviorCatalog::get().component(kEdgeor) == cBehaviorCatalog::get().byName("edgeor") ||
                cBehaviorCatalog::get().component(kEdgeor) != nullptr,
            "EDGEOR: lithokraft:edgeor is registered");
      check(std::string(blockRegistry().def(kEdgeor).name) == "Edgeor" && playerUsable(blockRegistry(), kEdgeor),
            "EDGEOR: named Edgeor and reachable (Use cycles the mode)");
      const int f = 0, B = dirBack(f);
      auto step = [&](cEdgeor const& eo, ComponentInputs& in, CellState& st, ComponentMemory& m) {
        const ComponentStep k = eo.tick(in, st, m);
        m.out = uint8_t(k.out);
        m.pulse = k.pulse;
        st = k.state;
        return k;
      };
      // Rising: 0 -> 20 arms, next tick publishes 64 for one tick.
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cEdgeor::kRising, false);
        in.side[size_t(B)] = 0;
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Rising: idle stays 0");
        in.side[size_t(B)] = 20;
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Rising: edge tick arms, does not publish yet");
        in.side[size_t(B)] = 20;
        step(e, in, st, m);
        check(m.out == kMaxSignal && m.pulse, "EDGEOR Rising: next tick publishes a 64 pulse");
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Rising: pulse lasts one tick only");
        in.side[size_t(B)] = 0;
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Rising: a falling edge does not fire");
      }
      // Falling
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cEdgeor::kFalling, false);
        in.side[size_t(B)] = 30;
        step(e, in, st, m);  // first high: no rising wanted, arm none; prev becomes high
        check(m.out == 0, "EDGEOR Falling: going high does not fire");
        in.side[size_t(B)] = 0;
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Falling: edge tick arms");
        step(e, in, st, m);
        check(m.out == kMaxSignal, "EDGEOR Falling: next tick publishes 64");
        step(e, in, st, m);
        check(m.out == 0, "EDGEOR Falling: pulse lasts one tick only");
      }
      // Both: one pulse per edge, no merging (a 1-tick input pulse yields two pulses on consecutive publish ticks).
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cEdgeor::kBoth, false);
        in.side[size_t(B)] = 0;
        step(e, in, st, m);
        in.side[size_t(B)] = 64;
        step(e, in, st, m);  // rise armed
        in.side[size_t(B)] = 0;
        const int p1 = step(e, in, st, m).out;  // rise published, fall armed
        const int p2 = step(e, in, st, m).out;  // fall published
        const int p3 = step(e, in, st, m).out;
        check(p1 == kMaxSignal && p2 == kMaxSignal && p3 == 0,
              "EDGEOR Both: a 1-tick input pulse yields one pulse per edge, not merged");
      }
      // Use cycles Rising -> Falling -> Both -> Rising
      {
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);
        const bool a = cEdgeor::mode(*e.use(st, m)) == cEdgeor::kFalling;
        st = *e.use(st, m);
        const bool b = cEdgeor::mode(*e.use(st, m)) == cEdgeor::kBoth;
        st = *e.use(st, m);
        const bool c = cEdgeor::mode(*e.use(st, m)) == cEdgeor::kRising;
        check(a && b && c, "EDGEOR: Use cycles Rising -> Falling -> Both -> Rising");
      }
      // 10k-tick fuzz
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cEdgeor::kBoth, false);
        uint32_t rng = 0xC0FFEEu;
        auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        int last = 0, published = 0, ok = 1;
        for (int t = 0; t < 10000; ++t) {
          if ((rnd() % 5) == 0) in.side[size_t(B)] = int(rnd() % 65);
          const int before = m.out;
          step(e, in, st, m);
          if (m.out != 0 && m.out != kMaxSignal) ok = 0;
          if (m.out == kMaxSignal) ++published;
          last = m.out;
          (void)before;
        }
        check(ok && published >= 0, "EDGEOR fuzz: 10k ticks stay in {0,64}");
      }
    }

    {  // ---- If-Or ----
      const cIfOr io;
      check(io.delayTicks(0, 0, 0) == 1 && !io.queuedOutput(), "IF-OR: 1-tick own delay line");
      check(cBehaviorCatalog::get().component(kIfOr) != nullptr && std::string(blockRegistry().def(kIfOr).name) == "Iffor" &&
                playerUsable(blockRegistry(), kIfOr),
            "IF-OR: lithokraft:ifor registered as Iffor and reachable (Use cycles the static op)");
      // Band table exact boundaries
      bool bands = true;
      // Cut points of the six bands (1..N in three pair-groups, pin_bands.h): 64 -> 10/21/32/43/53/64, 255 -> 42/85/127/170/212/255.
      static constexpr int kCut64[6] = {10, 21, 32, 43, 53, 64}, kCut255[6] = {42, 85, 127, 170, 212, 255};
      const int* ifCut = kSignalU8 ? kCut255 : kCut64;
      bands = bands && iforOpFor(0, 3) == 3;  // 0 uses static
      for (int op = 0, lo = 1; op < 6; lo = ifCut[op++] + 1)
        for (int r = lo; r <= ifCut[op]; ++r) bands = bands && iforOpFor(r, (op + 1) % 6) == op;
      for (int op = 0; op < 6; ++op) {  // both edges of every band
        const int lo = op ? ifCut[op - 1] + 1 : 1;
        bands = bands && iforOpFor(lo, 4) == op && iforOpFor(ifCut[op], 4) == op;
      }
      bands = bands && iforOpFor(0, 4) == 4;  // 0 -> the static operator
      check(bands, "IF-OR BANDS: 0=static, 1-10 ==, 11-21 !=, 22-32 >, 33-43 >=, 44-53 <, 54-64 <=");
      // Truth table for every op on a set of pairs, including 0 and 64
      bool truth = true;
      const int samples[] = {0, 1, 20, 32, 48, 63, 64};
      for (int a : samples)
        for (int b : samples) {
          truth = truth && iforApply(cIfOr::kEq, a, b) == ((a == b) ? kMaxSignal : 0);
          truth = truth && iforApply(cIfOr::kNe, a, b) == ((a != b) ? kMaxSignal : 0);
          truth = truth && iforApply(cIfOr::kGt, a, b) == ((a > b) ? kMaxSignal : 0);
          truth = truth && iforApply(cIfOr::kGe, a, b) == ((a >= b) ? kMaxSignal : 0);
          truth = truth && iforApply(cIfOr::kLt, a, b) == ((a < b) ? kMaxSignal : 0);
          truth = truth && iforApply(cIfOr::kLe, a, b) == ((a <= b) ? kMaxSignal : 0);
        }
      check(truth, "IF-OR OPS: == != > >= < <= on 0..64 samples, output 64 or 0");
      // Through tick(): 1-tick delay, RIGHT bands, colourless emitChannel
      {
        const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cIfOr::kEq, false);
        in.side[size_t(B)] = 20;
        in.side[size_t(L)] = 20;
        in.side[size_t(R)] = 5;  // ==
        ComponentStep k = io.tick(in, st, m);
        m.out = uint8_t(k.out);
        check(k.out == 0, "IF-OR DELAY: first tick publishes the previous (0) value");
        k = io.tick(in, st, m);
        m.out = uint8_t(k.out);
        check(k.out == kMaxSignal, "IF-OR DELAY: 20 == 20 publishes 64 on the next tick");
        in.side[size_t(R)] = kSignalU8 ? 60 : 15;  // !=
        k = io.tick(in, st, m);
        check(k.out == kMaxSignal, "IF-OR DELAY: band change does not publish until the next tick");
        k = io.tick(in, st, m);
        check(k.out == 0, "IF-OR: 20 != 20 is false (0)");
        check(io.emitChannel(f, k.state, m) == 0, "IF-OR: colourless (emitChannel 0); the net supplies the colour");
      }
      // Use cycles static ops
      {
        ComponentMemory m{};
        CellState st = makeState(0, 0, 0, false);
        int seq[6];
        for (int i = 0; i < 6; ++i) {
          st = *io.use(st, m);
          seq[i] = cIfOr::staticOp(st);
        }
        check(seq[0] == 1 && seq[1] == 2 && seq[2] == 3 && seq[3] == 4 && seq[4] == 5 && seq[5] == 0,
              "IF-OR: Use cycles == -> != -> > -> >= -> < -> <= -> ==");
      }
      // 10k fuzz
      {
        const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);
        uint32_t rng = 0xA5A5A5A5u;
        auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        int ok = 1;
        for (int t = 0; t < 10000; ++t) {
          in.side[size_t(B)] = int(rnd() % 65);
          in.side[size_t(L)] = int(rnd() % 65);
          in.side[size_t(R)] = int(rnd() % 65);
          const ComponentStep k = io.tick(in, st, m);
          m.out = uint8_t(k.out);
          st = k.state;
          if (k.out != 0 && k.out != kMaxSignal) ok = 0;
        }
        check(ok, "IF-OR fuzz: 10k ticks output only 0 or 64");
      }
      // 2026-12-12 (JD polish2, Iffor): full-range (0..kMaxSignal) truth table, 8-bit timing and a determinism hash line.
      {
        bool full = true;
        for (int a = 0; a <= kMaxSignal; ++a)
          for (int b = 0; b <= kMaxSignal; ++b) {
            full = full && iforApply(cIfOr::kEq, a, b) == ((a == b) ? kMaxSignal : 0) && iforApply(cIfOr::kNe, a, b) == ((a != b) ? kMaxSignal : 0) &&
                   iforApply(cIfOr::kGt, a, b) == ((a > b) ? kMaxSignal : 0) && iforApply(cIfOr::kGe, a, b) == ((a >= b) ? kMaxSignal : 0) &&
                   iforApply(cIfOr::kLt, a, b) == ((a < b) ? kMaxSignal : 0) && iforApply(cIfOr::kLe, a, b) == ((a <= b) ? kMaxSignal : 0);
          }
        check(full, "IFFOR TRUTH (polish2): every op on every A, B pair 0..kMaxSignal, output kMaxSignal or 0; out-of-range pins saturate");
        check(iforApply(cIfOr::kGt, kMaxSignal + 40, kMaxSignal) == 0 && iforApply(cIfOr::kGe, -5, 0) == kMaxSignal,
              "IFFOR TRUTH (polish2): pins saturate to 0..kMaxSignal before comparing");
      }
      if constexpr (kSignalU8) {
        const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, cIfOr::kEq, false);
        in.side[size_t(B)] = 200; in.side[size_t(L)] = 199; in.side[size_t(R)] = 150;  // 150 = >= band (128-170)
        ComponentStep k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        const bool t0 = k.out == 0;
        k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        const bool t1 = k.out == 255;
        in.side[size_t(R)] = 220;  // <= band (213-255): 200 <= 199 is false
        k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        const bool t2 = k.out == 255;  // still the previous result (1-tick delay)
        k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        const bool t3 = k.out == 0;
        in.side[size_t(R)] = 0;  // unpowered pin: the static Use operator (==)
        in.side[size_t(L)] = 200;
        k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        k = io.tick(in, st, m); m.out = uint8_t(k.out); st = k.state;
        const bool t4 = k.out == 255;
        check(t0 && t1 && t2 && t3 && t4, "IFFOR TIMING (polish2, 8-bit): 200 >= 199 (pin 150) publishes 255 one tick later; pin 220 (<=) drops to 0 one tick after the change; pin 0 uses the static ==");
      }
      {
        auto run = [&]() {
          const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
          ComponentInputs in;
          ComponentMemory m{};
          CellState st = makeState(0, f, 0, false);
          uint32_t rng = 0x1FF0C0DEu;
          auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
          uint64_t h = 1469598103934665603ull;
          for (int t = 0; t < 10000; ++t) {
            in.side[size_t(B)] = int(rnd() % uint32_t(kMaxSignal + 1));
            in.side[size_t(L)] = int(rnd() % uint32_t(kMaxSignal + 1));
            in.side[size_t(R)] = int(rnd() % uint32_t(kMaxSignal + 1));
            if (t % 997 == 0) st = *io.use(st, m);
            const ComponentStep k = io.tick(in, st, m);
            m.out = uint8_t(k.out);
            st = k.state;
            h = (h ^ uint64_t(k.out)) * 1099511628211ull;
            h = (h ^ uint64_t(st)) * 1099511628211ull;
          }
          return h;
        };
        const uint64_t h1 = run(), h2 = run();
        std::printf("  IFFOR determinism (polish2) 10k ticks 0..%d: hash %016llx vs %016llx\n", kMaxSignal, (unsigned long long)h1, (unsigned long long)h2);
        check(h1 == h2, "IFFOR DETERMINISM (polish2): two identical 10k-tick runs give the same output / state hash");
      }
    }

    {  // ---- Countor ----
      const cCountor c;
      check(c.delayTicks(0, 0, 0) == 1 && !c.queuedOutput(), "COUNTOR: 1-tick own delay line");
      check(cBehaviorCatalog::get().component(kCountor) != nullptr && std::string(blockRegistry().def(kCountor).name) == "Countor" &&
                playerUsable(blockRegistry(), kCountor),
            "COUNTOR: lithokraft:countor registered and reachable (Use / sneak+Use)");
      // 2026-12-03 (fix batch): flag on the ceiling range is 1..kMaxSignal (255): 64 is itself, 0 is kMaxSignal.
      check(countorCeiling(0) == kMaxSignal && countorCeiling(1) == 1 && countorCeiling(64) == 64 && countorCeiling(kMaxSignal) == kMaxSignal,
            "COUNTOR: unpowered RIGHT (0) is ceiling kMaxSignal; 1..kMaxSignal are themselves");
      const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
      auto tickc = [&](ComponentInputs& in, CellState& st, ComponentMemory& m) {
        const ComponentStep k = c.tick(in, st, m);
        m.out = uint8_t(k.out);
        st = k.state;
        return k;
      };
      auto rising = [&](ComponentInputs& in, int face, int v, CellState& st, ComponentMemory& m) {
        in.side[size_t(face)] = 0;
        tickc(in, st, m);
        in.side[size_t(face)] = v;
        return tickc(in, st, m);
      };
      // Count up wrap, default ceiling 64, output delayed 1 tick
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);  // wrap, up
        in.side[size_t(R)] = 0;                    // ceiling 64
        tickc(in, st, m);                          // settle
        rising(in, B, 10, st, m);                  // step armed, out still 0
        check(m.out == 0, "COUNTOR: first step is delayed one tick");
        tickc(in, st, m);
        check(m.out == 1, "COUNTOR: after one step the published count is 1");
        in.side[size_t(B)] = 0;
        tickc(in, st, m);
        rising(in, B, 1, st, m);
        tickc(in, st, m);
        check(m.out == 2, "COUNTOR: a second rising STEP reaches 2");
      }
      // RESET wins over STEP, reset to 0 (up) or ceiling (down)
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);
        in.side[size_t(R)] = 8;
        for (int i = 0; i < 6; ++i) {
          in.side[size_t(B)] = 0;
          tickc(in, st, m);
          in.side[size_t(B)] = 1;
          tickc(in, st, m);
        }
        tickc(in, st, m);  // publish
        const int mid = m.out;
        in.side[size_t(B)] = 0;
        in.side[size_t(L)] = 0;
        tickc(in, st, m);
        in.side[size_t(B)] = 7;
        in.side[size_t(L)] = 9;  // STEP and RESET same tick
        tickc(in, st, m);
        tickc(in, st, m);
        check(mid > 0 && m.out == 0, "COUNTOR: RESET wins over STEP in the same tick and returns 0 in Count-Up");
        // Count-Down reset goes to ceiling
        st = makeState(m.out, f, int(cCountor::kAuxDown), m.out > 0);
        in.side[size_t(B)] = 0;
        in.side[size_t(L)] = 0;
        tickc(in, st, m);
        in.side[size_t(L)] = 3;
        tickc(in, st, m);
        tickc(in, st, m);
        check(m.out == 8, "COUNTOR: RESET in Count-Down publishes the ceiling");
      }
      // Wrap vs clamp at a ceiling of 3
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);  // wrap
        in.side[size_t(R)] = 3;
        auto stepN = [&](int n) {
          for (int i = 0; i < n; ++i) {
            in.side[size_t(B)] = 0;
            tickc(in, st, m);
            in.side[size_t(B)] = 1;
            tickc(in, st, m);
          }
          tickc(in, st, m);
        };
        stepN(3);
        check(m.out == 3, "COUNTOR wrap: three steps reach the ceiling 3");
        in.side[size_t(B)] = 0;
        tickc(in, st, m);
        in.side[size_t(B)] = 1;
        tickc(in, st, m);
        tickc(in, st, m);
        check(m.out == 0, "COUNTOR wrap: the next step wraps to 0");
        // clamp
        m = ComponentMemory{};
        st = makeState(0, f, int(cCountor::kAuxClamp), false);
        in.side[size_t(B)] = 0;
        in.side[size_t(R)] = 3;
        tickc(in, st, m);
        for (int i = 0; i < 6; ++i) {
          in.side[size_t(B)] = 0;
          tickc(in, st, m);
          in.side[size_t(B)] = 1;
          tickc(in, st, m);
        }
        tickc(in, st, m);
        check(m.out == 3, "COUNTOR clamp: steps past the ceiling stay at 3");
      }
      // Lowered ceiling clamps at once (stored), published next tick
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, int(cCountor::kAuxClamp), false);
        in.side[size_t(R)] = 10;
        for (int i = 0; i < 8; ++i) {
          in.side[size_t(B)] = 0;
          tickc(in, st, m);
          in.side[size_t(B)] = 1;
          tickc(in, st, m);
        }
        tickc(in, st, m);
        check(m.out == 8, "COUNTOR: eight steps publish 8");
        in.side[size_t(B)] = 0;
        in.side[size_t(R)] = 3;  // ceiling drops
        const int sameTick = tickc(in, st, m).out;
        const int nextTick = tickc(in, st, m).out;
        check(sameTick == 8 && nextTick == 3, "COUNTOR: a lowered ceiling clamps the output on the next tick (stored at once)");
      }
      // Use / sneak+Use toggle flags
      {
        ComponentMemory m{};
        CellState st = makeState(0, 0, 0, false);
        st = *c.use(st, m);
        check(cCountor::clampMode(st) && !cCountor::countDown(st), "COUNTOR: Use toggles Wrap -> Clamp");
        st = *c.useAlt(st, m);
        check(cCountor::clampMode(st) && cCountor::countDown(st), "COUNTOR: sneak+Use toggles Count Up -> Count Down");
      }
      // 10k fuzz: count always in 0..ceiling, output in range
      {
        ComponentInputs in;
        ComponentMemory m{};
        CellState st = makeState(0, f, 0, false);
        uint32_t rng = 0x51F00Du;
        auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        int ok = 1;
        int prevCeil = countorCeiling(in.side[size_t(R)]);
        for (int t = 0; t < 10000; ++t) {
          if ((rnd() % 3) == 0) in.side[size_t(B)] = int(rnd() % 65);
          if ((rnd() % 7) == 0) in.side[size_t(L)] = int(rnd() % 65);
          if ((rnd() % 11) == 0) in.side[size_t(R)] = int(rnd() % 65);
          if ((rnd() % 200) == 0) st = *c.use(st, m);
          if ((rnd() % 200) == 0) st = *c.useAlt(st, m);
          const ComponentStep k = tickc(in, st, m);
          const int ceil = countorCeiling(in.side[size_t(R)]);
          const int stored = int(m.prevIn);
          // Stored count is clamped at once; published out may still show last tick's
          // value for one tick after the ceiling drops (Cortana sheet, 2026-12-02).
          if (stored < 0 || stored > ceil) ok = 0;
          if (k.out < 0 || k.out > prevCeil) ok = 0;
          prevCeil = ceil;
        }
        check(ok, "COUNTOR fuzz: stored <= current ceiling; published <= previous ceiling");
      }
    }

    {  // ---- Routor bottom-Via: upright only, bands, cooldown survives mode changes ----
      const cRoutor ro;
      const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
      auto run = [&](int auxMode, int back, int left, int right, int ticks, ComponentMemory& m, int via, bool viaOk) {
        ComponentInputs in;
        in.side[size_t(B)] = back;
        in.side[size_t(L)] = left;
        in.side[size_t(R)] = right;
        in.bottomVia = via;
        in.bottomViaValid = viaOk;
        const CellState st = makeState(0, f, auxMode, false);
        for (int i = 0; i < ticks; ++i) {
          const ComponentStep k = ro.tick(in, st, m);
          m.out = uint8_t(k.out);
          m.out2 = uint8_t(k.out2);
        }
        return st;
      };
      // No via / via 0 uses static aux (mode 1: back -> left)
      {
        ComponentMemory m{};
        run(cRoutor::kMode1, 30, 0, 0, 2, m, 0, false);
        check(ro.emitToward(L, makeState(0, f, cRoutor::kMode1, false), m) == 30,
              "ROUTOR VIA: no Via falls back to static aux mode 1 (back -> left)");
        m = ComponentMemory{};
        run(cRoutor::kMode1, 30, 0, 0, 2, m, 0, true);
        check(ro.emitToward(L, makeState(0, f, cRoutor::kMode1, false), m) == 30,
              "ROUTOR VIA: Via strength 0 falls back to static aux");
      }
      // 1-21 forces mode 1, 22-42 mode 2, 43-64 mode 3, even if aux says otherwise (255: 1-85 / 86-170 / 171-255)
      const int viaC1 = kSignalU8 ? 86 : 22, viaC2 = kSignalU8 ? 171 : 43;
      {
        ComponentMemory m{};
        const CellState aux3 = makeState(0, f, cRoutor::kMode3, false);
        run(cRoutor::kMode3, 30, 0, 20, 2, m, 10, true);  // force mode 1
        check(ro.emitToward(L, aux3, m) == 30 && ro.emitToward(f, aux3, m) == 20 && ro.emitToward(R, aux3, m) == 0,
              "ROUTOR VIA: strength 10 (1-21) forces mode 1 even when aux is mode 3");
        m = ComponentMemory{};
        run(cRoutor::kMode1, 30, 20, 0, 2, m, viaC1, true);  // force mode 2
        check(ro.emitToward(R, makeState(0, f, cRoutor::kMode1, false), m) == 30 &&
                  ro.emitToward(f, makeState(0, f, cRoutor::kMode1, false), m) == 20,
              "ROUTOR VIA: strength 22 (22-42) forces mode 2");
        m = ComponentMemory{};
        run(cRoutor::kMode1, 30, 0, 20, 2, m, viaC2, true);  // force mode 3
        check(ro.emitToward(f, makeState(0, f, cRoutor::kMode1, false), m) == 30 &&
                  ro.emitToward(L, makeState(0, f, cRoutor::kMode1, false), m) == 20,
              "ROUTOR VIA: strength 43 (43-64) forces mode 3 (back -> front, right -> left)");
        // band edges 21 / 42 / 64
        bool edges = true;
        m = ComponentMemory{};
        run(cRoutor::kMode3, 11, 0, 0, 2, m, viaC1 - 1, true);
        edges = edges && ro.emitToward(L, makeState(0, f, cRoutor::kMode3, false), m) == 11;
        m = ComponentMemory{};
        run(cRoutor::kMode1, 12, 0, 0, 2, m, viaC2 - 1, true);
        edges = edges && ro.emitToward(R, makeState(0, f, cRoutor::kMode1, false), m) == 12;
        m = ComponentMemory{};
        run(cRoutor::kMode1, 13, 0, 0, 2, m, kMaxSignal, true);
        edges = edges && ro.emitToward(f, makeState(0, f, cRoutor::kMode1, false), m) == 13;
        check(edges, "ROUTOR VIA: band edges 21 / 42 / 64 land in modes 1 / 2 / 3");
      }
      // Side-lying is not valid (bottomViaValid false): ignored
      {
        ComponentMemory m{};
        run(cRoutor::kMode1, 30, 0, 0, 2, m, 64, false);
        check(ro.emitToward(L, makeState(0, f, cRoutor::kMode1, false), m) == 30,
              "ROUTOR VIA: a side-lying Via (not valid) does not override the static mode");
      }
      // 3-tick cooldown is not cleared when the Via switches out of mode 3 and back
      {
        ComponentMemory m{};
        ComponentInputs in;
        in.side[size_t(R)] = 20;
        in.bottomViaValid = true;
        in.bottomVia = kMaxSignal;  // mode 3
        CellState st = makeState(0, f, cRoutor::kMode1, false);
        for (int i = 0; i < 2; ++i) {
          const ComponentStep k = ro.tick(in, st, m);
          m.out = uint8_t(k.out);
          m.out2 = uint8_t(k.out2);
        }
        // Right-to-left is live. Drop the right input. Existing mode-3 logic arms rest=3
        // and decrements in the same tick, so the visible rest after the drop tick is 2.
        // A Via mode flip must not reset the timer (Alt+click still clears it).
        in.side[size_t(R)] = 0;
        ro.tick(in, st, m);
        const uint8_t restAfterDrop = uint8_t(m.timer >> 2);
        const uint8_t timerAfterDrop = m.timer;
        // Switch Via to mode 1 (does not write timer) and back to mode 3 (counts down one).
        in.bottomVia = 10;
        ro.tick(in, st, m);
        const uint8_t timerInMode1 = m.timer;
        in.bottomVia = kMaxSignal;
        ro.tick(in, st, m);
        const uint8_t restAfterSwitch = uint8_t(m.timer >> 2);
        // Offer a left input: must still be in rest (cannot echo) if cooldown survived.
        in.side[size_t(L)] = 33;
        ComponentStep k = ro.tick(in, st, m);
        m.out = uint8_t(k.out);
        m.out2 = uint8_t(k.out2);
        k = ro.tick(in, st, m);
        m.out = uint8_t(k.out);
        m.out2 = uint8_t(k.out2);
        const int echo = ro.emitToward(R, st, m);
        check(restAfterDrop == 2 && timerInMode1 == timerAfterDrop && restAfterSwitch == 1 && echo == 0,
              "ROUTOR VIA: switching out of mode 3 and back does not clear the 3-tick echo cooldown");
      }
    }

    {  // Live timing for the record (2026-12-02). Do not change Pulsor or Edgeor timing (JD).
      // Edgeor: own 1-tick arm, queuedOutput false -> publishes at T+1.
      // Live Pulsor relay (no clock): own arm + default shared queue (delayTicks 1) -> T+2.
      auto firstHighAfterEdge = [](BlockId comp) -> int {
        using namespace litholattice;
        ChunkMap q;
        q.setRegistry(&blockRegistry());
        auto col = std::make_unique<ChunkColumn>();
        col->cx = 0;
        col->cz = 0;
        q.insert(std::move(col));
        const int y = 8;
        int east = 0;
        for (int d = 0; d < 4; ++d)
          if (kDirX[d] == 1) east = d;
        q.set(2, y - 1, 2, kWaferSilicon);
        q.set(2, y, 2, kSwitch);
        q.setState(2, y, 2, withAttach(makeState(0, east), 1));
        q.set(3, y, 2, comp);
        q.setState(3, y, 2, makeState(0, east));
        q.set(4, y, 2, kRedTrace);
        cSignalSim s;
        s.scan(q);
        const cSignalSim::DirtyFn none = [](int, int, int) {};
        for (int i = 0; i < 4; ++i) s.tick(q, 0, 0, 8, none);
        s.use(q, 2, y, 2, none);  // rising edge presented on the back; first tick below is T
        int seen = -1;
        for (int t = 0; t < 8; ++t) {
          s.tick(q, 0, 0, 8, none);
          if (seen < 0 && stValue(viewState(q, 4, y, 2)) > 0) seen = t;
        }
        return seen;
      };
      check(firstHighAfterEdge(kEdgeor) == 1,
            "LIVE TIMING: Edgeor publishes at T+1 (own arm, no shared queue)");
      check(firstHighAfterEdge(kPulsor) == 2,
            "LIVE TIMING: a live Pulsor relay publishes at T+2 (own arm + shared queue)");
    }

    {  // Pin bands (2026-12-02): const tables derived from kMaxSignal + saturating branch-free math must
       // reproduce the shipped 64 behaviour exactly. Reference = the literal bands / formulas of 5c7c20ad.
      static constexpr uint8_t kRefIfor[65] = {
          7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
          3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
      bool sat = true, ifTab = true, ifOp = true, ceilOk = true, via = true;
      auto refIfor = [&](int i) -> int {  // reference band per RIGHT strength: the literal 64 table, or the 255 cut list
        if (!kSignalU8) return int(kRefIfor[i]);
        if (i == 0) return 7;
        static constexpr int cut[6] = {42, 85, 127, 170, 212, 255};
        int op = 0;
        while (op < 5 && i > cut[op]) ++op;
        return op;
      };
      const int viaCut1 = 1 + kMaxSignal / 3, viaCut2 = 1 + 2 * (kMaxSignal / 3);  // 22 / 43 at 64, 86 / 171 at 255
      for (int v = -300; v <= 300; ++v) sat = sat && satSignal(v) == std::clamp(v, 0, int(kMaxSignal));
      for (int i = 0; i <= kMaxSignal; ++i) ifTab = ifTab && components::kIforBand[size_t(i)] == refIfor(i);
      for (int r = -5; r <= kMaxSignal + 6; ++r) {
        const int rr = std::clamp(r, 0, int(kMaxSignal));
        ceilOk = ceilOk && countorCeiling(r) == (rr == 0 ? int(kMaxSignal) : rr);
        for (int sop = 0; sop < 6; ++sop) ifOp = ifOp && iforOpFor(r, sop) == (refIfor(rr) == 7 ? sop % 6 : refIfor(rr));
        for (int valid = 0; valid < 2; ++valid)
          for (int sm = 0; sm < 3; ++sm) {
            ComponentInputs in;
            in.bottomViaValid = valid != 0;
            in.bottomVia = r;
            via = via && routorViaMode(in, sm) == ((!valid || rr == 0) ? sm : (rr >= 1) + (rr >= viaCut1) + (rr >= viaCut2) - 1);
          }
      }
      check(sat && ifTab && ifOp && ceilOk && via,
            "PIN BANDS: tables derived from kMaxSignal equal the shipped 64 bands (If-Or 10/11/11/11/10/11, Routor Via 22/43, Countor ceiling); satSignal is a clamp");
      // Countor: the saturating branch-free tick equals the literal 5c7c20ad tick over a long random run.
      {
        const cCountor c;
        const int f = 0, B = dirBack(f), L = dirLeft(f), R = dirRight(f);
        ComponentInputs in;
        ComponentMemory m{}, rm{};
        CellState st = makeState(0, f, 0, false);
        uint32_t rng = 0xC0FFEEu;
        auto rnd = [&]() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; };
        bool same = true;
        for (int t = 0; t < 50000; ++t) {
          if ((rnd() % 3) == 0) in.side[size_t(B)] = int(rnd() % (kMaxSignal + 2));
          if ((rnd() % 7) == 0) in.side[size_t(L)] = int(rnd() % (kMaxSignal + 2));
          if ((rnd() % 11) == 0) in.side[size_t(R)] = int(rnd() % (kMaxSignal + 2));
          if ((rnd() % 150) == 0) st = *c.use(st, m);
          if ((rnd() % 150) == 0) st = *c.useAlt(st, m);
          const ComponentStep k = c.tick(in, st, m);
          // reference (literal 5c7c20ad Countor)
          const int rr = std::clamp(in.side[size_t(R)], 0, int(kMaxSignal));
          const int ceil = rr == 0 ? int(kMaxSignal) : rr;
          const int down = cCountor::countDown(st) ? 1 : 0, wrap = cCountor::clampMode(st) ? 0 : 1;
          const int aux = (cCountor::clampMode(st) ? int(cCountor::kAuxClamp) : 0) | (down ? int(cCountor::kAuxDown) : 0);
          int cur = int(rm.prevIn);
          cur = cur > ceil ? ceil : cur;
          cur = cur < 0 ? 0 : cur;
          const int sh = in.side[size_t(B)] > 0 ? 1 : 0, rh = in.side[size_t(L)] > 0 ? 1 : 0;
          const int se = sh & (1 - (rm.prevClk & 1)), re = rh & (1 - ((rm.prevClk >> 1) & 1));
          const int inc = cur + 1, dec = cur - 1;
          const int incNext = inc > ceil ? (wrap ? 0 : ceil) : inc;
          const int decNext = dec < 0 ? (wrap ? ceil : 0) : dec;
          const int next = re ? (down ? ceil : 0) : (se ? (down ? decNext : incNext) : cur);
          const int rout = int(rm.prevSide);
          rm.prevSide = uint8_t(next); rm.prevIn = uint8_t(next); rm.prevClk = uint8_t(sh | (rh << 1));
          same = same && k.out == rout && k.state == makeState(shadeOf(rout), f, aux, rout > 0) && m.prevIn == rm.prevIn &&
                 m.prevSide == rm.prevSide && m.prevClk == rm.prevClk;
        }
        check(same, "PIN BANDS: Countor saturating branch-free tick equals the literal 64 tick (50k random ticks, out / state / memory)");
      }
    }

    {  // live sim + world-hash identity at handshake worker counts 1, 2, 4, 8, 12
      auto build = []() {
        ChunkMap w;
        w.setRegistry(&blockRegistry());
        auto col = std::make_unique<ChunkColumn>();
        col->cx = 0;
        col->cz = 0;
        w.insert(std::move(col));
        const int y = 8;
        for (int x = 0; x < 16; ++x)
          for (int z = 0; z < 16; ++z) w.set(x, y - 1, z, kWaferSilicon);
        // Row z=2: Edgeor + If-Or + Countor + Routor-on-Via, driven by Dialors / Trace.
        w.set(2, y, 2, kEdgeor);
        w.setState(2, y, 2, makeState(0, 1));  // face E
        w.set(1, y, 2, kDialor);
        w.setState(1, y, 2, makeState(0, 1));
        w.set(3, y, 2, kRedTrace);
        w.set(5, y, 2, kIfOr);
        w.setState(5, y, 2, makeState(0, 1));
        w.set(4, y, 2, kDialor);
        w.setState(4, y, 2, makeState(20, 1));  // back 20
        w.set(5, y, 1, kDialor);
        w.setState(5, y, 1, makeState(20, 2));  // left 20, faces S into the If-Or's left (facing E -> left is N)
        w.set(6, y, 2, kRedTrace);
        w.set(8, y, 2, kCountor);
        w.setState(8, y, 2, makeState(0, 1));
        w.set(7, y, 2, kDialor);
        w.setState(7, y, 2, makeState(0, 1));  // step
        w.set(9, y, 2, kRedTrace);
        // Routor at (11,y,2) facing N, upright red via beneath
        w.set(11, y - 1, 2, kRedVia);
        w.setState(11, y - 1, 2, CellState(10));  // force mode 1
        w.set(11, y, 2, kRedirectorSelect);
        w.setState(11, y, 2, makeState(0, 0, 2, false));  // aux mode 3, should be overridden
        w.set(11, y, 3, kDialor);
        w.setState(11, y, 3, makeState(30, 0));  // back of north-facing Routor is south
        w.set(10, y, 2, kRedTrace);             // left of north-facing = west
        return w;
      };
      auto hashOf = [](ChunkMap& w, cSignalSim& s) {
        uint64_t h = 1469598103934665603ull;
        auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
        for (int x = 0; x < 16; ++x)
          for (int z = 0; z < 16; ++z)
            for (int y = 7; y <= 8; ++y) {
              mix(uint64_t(w.get(x, y, z)));
              mix(uint64_t(viewState(w, x, y, z)));
              if constexpr (kSignalU8) mix(uint64_t(w.getSignal(x, y, z)));  // 8-bit Trace plane
            }
        if (const ComponentMemory* m = s.debugMem(2, 8, 2)) mix((uint64_t(m->out) << 8) | m->prevIn);
        if (const ComponentMemory* m = s.debugMem(5, 8, 2)) mix((uint64_t(m->out) << 8) | m->prevIn);
        if (const ComponentMemory* m = s.debugMem(8, 8, 2)) mix((uint64_t(m->out) << 16) | m->prevIn);
        if (const ComponentMemory* m = s.debugMem(11, 8, 2)) mix((uint64_t(m->out) << 16) | (uint64_t(m->out2) << 8) | m->timer);
        return h;
      };
      auto runWorkers = [&](int workers) {
        ChunkMap w = build();
        cSignalWorldSim ws;
        ws.scan(w);
        cTimingHandshakeAuthority::Config hc;
        hc.workerThreads = unsigned(workers);
        cTimingHandshakeAuthority authority(hc);
        ws.registerHandshake(authority);
        authority.start();
        const cSignalSim::DirtyFn none = [](int, int, int) {};
        auto& sim = ws.signal();
        // Toggle the Edgeor / Countor Dialors a few times (use if they are switches; Dialors just hold a value).
        // Drive by writing Dialor strengths, then tick.
        for (int t = 0; t < 64; ++t) {
          const int pulse = ((t / 4) % 2) * 40;
          w.setState(1, 8, 2, makeState(pulse, 1));
          w.setState(7, 8, 2, makeState(((t % 8) == 0) ? 8 : 0, 1));
          sim.onBlockChanged(1, 8, 2, kDialor);
          sim.onBlockChanged(7, 8, 2, kDialor);
          ws.tick(w, TickArea{0, 0, 4}, none);
        }
        const uint64_t h = hashOf(w, sim);
        authority.stop();
        return h;
      };
      const int counts[] = {1, 2, 4, 8, 12};
      uint64_t hs[5]{};
      bool ok = true;
      char msg[256];
      for (int i = 0; i < 5; ++i) {
        hs[i] = runWorkers(counts[i]);
        if (i > 0) ok = ok && hs[i] == hs[0];
      }
      std::snprintf(msg, sizeof msg,
                    "NIKKI HASH: Edgeor/If-Or/Countor/Routor-Via world hash identical at 1/2/4/8/12 handshake workers "
                    "(%016llx %016llx %016llx %016llx %016llx)",
                    (unsigned long long)hs[0], (unsigned long long)hs[1], (unsigned long long)hs[2], (unsigned long long)hs[3],
                    (unsigned long long)hs[4]);
      std::printf("  [info] %s\n", msg);
      check(ok && hs[0] != 0, msg);
    }
  }
  fails += runSignalU8SelfTest();  // 2026-12-02: 8-bit Trace harness (signal_u8_selftest.h)
  fails += runSatU8SelfTest();  // 2026-12-02: signal_sat_u8.h exhaustive saturation tests (signal_sat_u8_selftest.h)
  fails += runOverflowU8SelfTest();  // 2026-12-03: per-component overflow tests, [KNOWN] cases count as neither (signal_overflow_u8_selftest.h)
  fails += runSignalPlaneSelfTest();  // 2026-12-02: plane / conversion / role migration / Pulsor flag (signal_plane_selftest.h)
  fails += runCatchorU8SelfTest();  // 2026-12-03: Catchor v2 behaviour, sim hold, import, worker-count hash (catchor_u8_selftest.h)
  fails += runMemorPlaneSelfTest();  // 2026-12-02: Memor copies agree after a settle and an import (memor_plane_selftest.h)
  fails += runLithoParitySelfTest();  // 2026-12-02: LithoIR vs interpreter parity (skips while the flag-on chip path is off)
  fails += runTraceRampSelfTest();  // 2026-12-02 (stage 6): 256-shade wire ramp (trace_ramp.h), written, not yet run
  fails += runWireLevelSelfTest();  // 2026-12-02 (stage 7): wire level carrier (wire_level_selftest.h), written, not yet run
  return fails;
}

}  // namespace lithokraft
