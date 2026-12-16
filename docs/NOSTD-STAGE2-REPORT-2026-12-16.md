# NoStd Stage 2 Report — game/content: the Trace describe() surface + signal erase_if

Executed 2026-12-16 per docs/NOSTD-STAGED-PLAN-2026-12-15.md, stage 2,
with the stage-1 method (census first, differential-proven facilities only,
one area end-to-end, full suite before/after compared at check-line and
hash level).

- Branch: `nostd/elfie-stage2`, in tree-scratch-nostd-s2.
- Base: stage-1 tip `ab474945aaa211db56dddf5bc6e0855fe577063e`
  (branch `nostd/elfie-stage1`), verified by hash before any conversion;
  landed main `e8a0274` (the cleanup changeset) is its ancestor, so this
  stage stacks on stage 1 exactly as the campaign has proceeded. Nothing
  pushed; landing is JD's ruling.
- Facilities used, unchanged from stage 1: `litholattice::format`
  (core/format.h) and `litholattice::eraseIf` (core/erase.h). No facility
  was extended; no new facility was needed.

## Conversions

std::format -> litholattice::format: **67 call sites in 22 files**, all in
game/LithoKraft/src/content (20 component files incl. torch.h, signal.cpp,
signal_selftest.cpp). `#include <format>` replaced by the house header in
all 22 files; no other <format> facility (vformat, format_string,
make_format_args) exists anywhere in game/ (verified by grep).

Spec census of the converted sites, identical to the stage-1 census:
`{}` x223, `{:.1f}` x1, `{:04x}` x2, `{:02x}` x1. All format strings are
literals; every spec is inside the house format() proven surface.

std::erase_if -> litholattice::eraseIf: **7 sites, all in
game/content/signal.cpp** (unscanColumn x5, edgeSplit x2), per the plan's
scope. The remaining erase_if/erase sites elsewhere in the tree were NOT
touched: texture_registry.cpp belongs to stage 2b, vk_renderer.cpp to
stage 4, and the game/game + tick_signal_posts.h sites stand for their
own later stages.

## The plan's flagged judgment call: float under a plain {}

**Zero sites.** The only floating-point argument in the whole surface is
`noteFrequency(note)` in sound_components.cpp, and it sits under `{:.1f}`,
the exact site shape the stage-1 differential proof covers (all 128 note
frequencies). Empirical backstop: the string `{float-without-spec}` (the
house marker) appears **0 times** in the after-run selftest output. There
is nothing to list; no site was absorbed silently.

## Proof, as observed on this tree

- Differential test (tools/nostd_diff_test.cpp, rebuilt and run here):
  **701,700 checks, 0 failures** — the facilities' stage-1 proof,
  reconfirmed on this base.
- C++17 smoke (tools/nostd_smoke17.cpp, `-std=c++17 -fsyntax-only`):
  exit 0. This stage removed a C++20 header (<format>) from 22 files and
  added no C++20-ism.
- Suite (ctest), run serially before and after in this tree:
  **48/50 both times**, the only failures being the two documented
  standing reds — #11 engine_sim (Archie H2 freeze recovery) and #41
  lithokraft_selftest (Pulsor binding + trace_bake_cpu pins). Neither is
  touched by this stage.
- lithokraft_selftest check lines: 2,173 lines, **identical before/after**
  (the only raw diffs are wall-clock timestamps of async log lines that
  interleave into check lines; timestamps normalized, the diff is empty).
  The two FAIL lines are the standing Pulsor and trace_bake_cpu lines,
  unchanged.
- engine_sim check lines: 136 lines, **identical** outright.
- Hashes: all 66 hash-bearing lines across both binaries are identical
  before/after. Headline values, unchanged: N7 per-tick hashes
  1121276243496467779 / 7472275113527941379 / 14527691670685360451;
  LL_WAKE parity d51c4e6632fe145b, 217e27859d91c53a, 1a395b27c38738f8,
  36f44991e7ba45bb; PUSHOR c8cca269f16bd708; NIKKI e2451202aa486c78;
  U8 04b43cfdeabb01b3; SIM-EDGE 6f39be106b32deab / 1c1c0c5440f6b5d9;
  ruins 2e9e952b805f5a1c; handshake 8b32b79d7d199812; Sync512 state
  43722b8590e4b251; diamond golden 0xd34ce4e17eae47ac.
  **NO GOLDEN HASH MOVED.** (The only numeric differences anywhere in
  the outputs are wall-clock durations and frame/read counters on the
  render-timing lines whose state hash is identical.)

## Bench note (parallel-run flakes, investigated, not conversion-caused)

Two `ctest -j4` runs of the converted tree intermittently failed
timing-sensitive tests that the serial run passes: lithokraft_headless_
harness's BUG-0002 pick checks ("no target" while walking/flying) and
engine_nemo_view's 5.0 ms frame-build wall-clock budget (missed at
5.496 ms under 4-way load; every nemo correctness fixture passed).
Both tests pass solo on the converted binaries (harness twice,
nemo_view once), and the serial full-suite run is the clean 48/50
above. The bench has 1.5 shared CPUs; these are load flakes, recorded
here so a later reader does not mistake them for conversion noise.

Configure note: this bench's system X11 dev headers (Xrandr, Xcursor)
are absent after a VM replacement; configure used the winetest
toolroot headers/libs (the stage-4 route) and FetchContent sources
chained from the cleanup tree's _deps, as stage 1 did. No tree source
was changed for the bench.

## Remaining tail

Stage 2 is complete as scoped; it has no 2-tail of its own. Next in the
plan is **stage 2b** (engine/assets span surface, closing the stage-1
procgen seam at Image::decodeSvg), then stage 3's span islands. The
two standing reds remain JD's separate rulings (trace_bake re-pin;
engine_sim H2 fix) and are untouched here.
