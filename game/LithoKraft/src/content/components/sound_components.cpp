// Sound-making components.
#include "litholattice/core/format.h"
#include "components.h"
#include "lithokraft/content/music.h"
#include "lithokraft/content/signal_plane.h"  // 8-bit Trace: component levels

namespace lithokraft::components {
namespace {

/// Back input strength = pitch (1..64 -> C2 upward in semitones), 0 = silent. Consumes the
/// signal (no output). Reports a Tone cue whenever the pitch changes; the game plays it on a
/// SID3 voice.
class cToneBlock final : public cCompBehavior {
 public:
  ComponentStep tick(const ComponentInputs& in, CellState st, ComponentMemory&) const override {
    const int f = stFacing(st), v = in.back(f);
    ComponentStep step = lkLevelStep({0, 0, makeState(v, f, 0, v > 0)}, v);  // 8-bit Trace: pitch = palette shade 0..64
    if (stValue(step.state) != stValue(st)) step.sound = SoundCue::Tone;  // on: the shade IS the pitch step (lkTonePitch)
    return step;
  }
  int emitToward(int, CellState, const ComponentMemory&) const override { return 0; }
  std::string describe(const BlockDef& d, CellState s) const override {
    const int v = shownLevel(s);  // 8-bit Trace: the real 0..255 input level
    if (!v) return litholattice::format("{} | silent | facing {}", d.name, facingName(stFacing(s)));
    const int note = noteForStrength(lkTonePitch(v));
    return litholattice::format("{} | s={} -> {} ({:.1f} Hz) | facing {}", d.name, v, noteName(note), noteFrequency(note),
                       facingName(stFacing(s)));
  }
};

}  // namespace

void registerSound(const Registrar& add) { add("tone", std::make_unique<cToneBlock>()); }

}  // namespace lithokraft::components
