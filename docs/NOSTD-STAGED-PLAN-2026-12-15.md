# NoStd Staged Plan — the removal campaign after stage 1

JD's ruling (2026-12-15): the code is not supposed to be using the standard
library; vendor implementations are not deterministic across implementations,
so the tree's facilities are written in-house, LithoRoot-style, source-first.
Stage 1 (done, this changeset): census, the first six house facilities with
differential proofs, and one determinism-critical area (procgen) converted
end-to-end. This plan orders what remains. Every stage follows the stage-1
method, which is not negotiable per stage:

1. Census the area first (facilities, call sites, consumers outside the area).
2. Any new house facility is adopted only where a differential test against
   the vendor original passes (the bitops.h rule).
3. One area end-to-end per stage; seams to unconverted areas are enumerated
   in the census/plan, never hidden.
4. Full suite before and after, compared at the level of individual check
   lines and hash values — not just pass/fail counts. Any hash movement is
   flagged at the top of the stage report with evidence.
5. Small commits; nothing is pushed anywhere without JD's ruling.

## Stage 2 — game/content: the Trace describe() surface + signal erase_if

- Convert all 67 std::format calls (22 component files) to house format().
  The facility is already proven (701,700 differential checks, including the
  tree's exact spec shapes and all 128 note frequencies). describe() strings
  are class (c) cosmetic but test-pinned, so the proof is lithokraft_selftest
  check-line identity before/after.
- Convert game/content/signal.cpp's std::erase_if to house eraseIf.
- Risk: low. The one judgment call: any describe() call discovered passing a
  float under a plain {} renders the house marker instead of a number — the
  stage report must list any such site rather than absorb it (census says
  there are none today).

## Stage 2b — engine/assets: span APIs, closing the procgen seam

- Convert assets' std::span surface (17 uses; public APIs in image.h,
  resource_pack.h, resource_loader.h, texture_registry.h, shader_library.h).
  This closes the one stage-1 seam (Image::decodeSvg).
- Unlike procgen, assets' span APIs ARE consumed outside the area (render,
  game, tools). The stage must census the consumers first and convert call
  sites in the same stage — View deliberately has no implicit conversion
  back to std::span, so a half-converted assets API will not compile, which
  is the point: the seam cannot silently persist.
- Also in assets: the defaulted operator<=> on mod_manifest/texture_registry
  types (house threeway spelling needed — core/threeway.h is a threading
  toggle, not this; a small compare facility or hand-written == and < per
  type), starts_with/ends_with in shader_library.cpp (house string-view
  helpers), std::erase_if in texture_registry.cpp (eraseIf, proven).
- Risk: medium — public API churn across module boundaries; keep it one
  stage, one pen, with the consumer census attached.

## Stage 3 — the small span islands

sprite (9), defrag (8), net/handshake (6), input (3), systerian (1),
audio (6): self-contained span surfaces, each convertible with the stage-1
method in isolation. net and systerian are class (a) (protocol, signing);
the rest are (b). Risk: low per island; do them as separate small stages so
a failure localizes.

## Stage 4 — render / render_vk (DELIBERATELY after a JD ruling)

- span (4 + 16), erase_if (vk_renderer), chrono-heavy presentation code.
- BLOCKER: the trace_bake_cpu goldens currently stand drifted from their
  pins with no recorded cause (cleanup crew's finding, left standing per
  the hash doctrine). Converting render before JD rules on the drift would
  mix conversion noise into an open determinism investigation. Render
  converts only after the drift is explained or deliberately re-pinned.

## Stage 5 — the unordered-iteration hazard (the largest live determinism risk)

- std::unordered_map/set iteration order is unspecified and differs across
  vendor libraries. Class (a) sites: game/content 28+10, game/game 25+26,
  engine/world 11, engine/sim 5+5, engine/index 6, engine/ai 11.
- This stage needs a facility decision from JD before code: (i) a house
  hash map with a defined iteration order (LithoRoot's hashtable is the
  in-tree reference implementation), or (ii) an ordered-storage discipline
  (insertion-ordered or key-sorted containers at sim boundaries), or
  (iii) per-site proof that iteration never reaches evaluation order or a
  hash, recorded in the census. Sites differ; the answer may be a mix, but
  it is JD's call, site class by site class.
- Risk: high if rushed — this is the stage most likely to move a golden
  hash by accident. Per-site conversion with per-site hash evidence.

## Stage 6 — std::function in evaluation paths

- sim 27, game/game 153, storage 36, core 26. Type-erased dispatch invites
  allocation variance and accidental mutable captures. Replace per area
  with the house patterns the tree already trusts (function pointers with
  explicit context, small static-dispatch tables, or a house delegate with
  a fixed inline buffer — facility to be designed and differentially
  tested for behavior, not performance folklore).
- Risk: medium-high; hot paths. One area per stage, suite + targeted
  determinism checks (the ledger jitter test is the sim proof).

## Stage 7 — libm transcendental determinism (needs JD's re-baseline ruling)

- Procgen's hash-pinned generation calls vendor sin/cos/pow/atan2
  (39/40/8/5 uses), none of which any standard requires to be correctly
  rounded; results already differ across vendor libms in the last ulp,
  and the golden pins currently encode THIS bench's libm.
- The honest fix is house math with pinned semantics (fixed-coefficient
  polynomial or fixed-point implementations, differentially tested for
  accuracy against high-precision references). Any such change MOVES the
  procgen golden hashes by design — that is a deliberate re-baseline,
  JD's explicit call, with the value census (which inputs move, by how
  much) presented before any code lands. Stage 1 deliberately did not
  touch arithmetic for exactly this reason.
- Risk: the highest in the campaign; also the deepest determinism win.

## Stage 8 — containers, strings, and the platform surface

- std::vector (3,349 uses), std::string (5,697), std::string_view (786),
  std::optional, std::filesystem (storage 125 — the world-permanence
  surface), streams. This is the largest structural lift and goes last,
  after stages 2–7 have proven the method at every smaller scale.
  LithoRoot's implementations are the reference; the native-side house
  containers should be designed against the tree's actual usage census
  (which stage 1's census file provides), not cloned from the standard.
- Includes the <chrono> discipline audit in sim (wall clock must never
  feed tick state — registered in the census hazard list).

## Stage 9 — atomics/threading surface and the language-standard ruling

- core's job system and sim's handshake run on std::atomic/std::thread
  (about 1,800 memory-order tokens). LithoWeave/LithoThread are the house
  answers on the wasm side; the native side is a design project of its
  own and goes last among equals.
- When stages 2–8 have removed the C++20-isms from engine/game, JD's
  C++17-vs-C++20 question stops being a rewrite: the CMake standard flip
  becomes a verification pass (the stage-1 house headers already compile
  as C++17 — see tools/nostd_smoke17.cpp). The remaining C++20 surface
  would be LithoRoot's own, which is house code by definition.
