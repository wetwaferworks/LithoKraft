# NoStd Census — standard library usage across LithoLattice + LithoKraft

Stage 1 of the stdlib removal campaign (JD's ruling, 2026-12-15: the code is not
supposed to be using the standard library; a vendor standard library is not
deterministic across implementations, so facilities the tree needs are written
in-house, in the LithoRoot style, and linked into the source first).

- Base: cleanup branch `cleanup/elfie-source-pass1` (40 commits on bad3957),
  suite at 48/50 with the two documented standing failures (engine_sim H2
  freeze-recovery defect; lithokraft_selftest Pulsor binding + trace_bake_cpu
  golden drift). Neither is touched by this campaign stage.
- Scope scanned: `engine/src/**`, `engine/tests/**`, `game/LithoKraft/**`
  (1,040 C++ source/header files). Excluded: `engine/lithoroot/**` (the in-house
  library itself — its std-named headers ARE the house implementation for the
  wasm sysroot, wasm32-only by design), third-party islands (miniaudio single
  header; AngelScript is a sanctioned exception per JD 2026-11-16), build
  output.
- Method: scripted census (every `#include <...>` and every `std::` facility
  token counted per area, plus targeted patterns for the C++20-isms). Counts
  below are occurrences unless marked "files".

## 1. Totals

Most-included std headers (files including): `<cstdint>` 372, `<vector>` 345,
`<string>` 320, `<algorithm>` 228, `<cstdio>` 190, `<cmath>` 141, `<memory>`
131, `<cstdlib>` 127, `<atomic>` 115, `<cstring>` 112, `<array>` 97,
`<functional>` 92, `<string_view>` 91, `<chrono>` 87, `<filesystem>` 81,
`<optional>` 77, `<map>` 59, `<thread>` 58, `<unordered_map>` 49, `<span>` 27
files, `<format>` 22 files, `<numbers>` 3 files.

Most-used facilities (occurrences): std::string 5,697; std::vector 3,349;
std::move 1,523; std::max 982; std::printf 894; std::string_view 786;
std::chrono::* 698; std::atomic + memory_order tokens ~1,800; std::to_string
615; std::filesystem::* 614; std::optional/nullopt 719; std::array 491;
std::function 410; std::sort 112; std::span 117; std::format 67;
std::unordered_map 126; std::unordered_set 66.

## 2. Classification by area

Classes: **(a) determinism-critical** — the facility's behavior can reach sim
state, a hash, serialization, or signal propagation; **(b) structural** — APIs,
containers, strings, platform glue whose variance cannot reach a hash;
**(c) cosmetic** — logging, describe strings, diagnostics (facility-level class,
noted where it differs from its area).

| Area | Class | Notes |
|---|---|---|
| engine/core | (a) | Hashing (counter_hash), job system, tick arena: the floor every deterministic system stands on. atomic/chrono heavy. |
| engine/sim | (a) | Signal propagation, Timing Handshake, tick ledger. std::function 27, unordered_map/set 5+5, chrono 46. No span/format/numbers. |
| engine/world | (a) | World state. unordered_map 11, string/vector heavy. |
| engine/procgen | (a) | Deterministic generation; every output is hash-pinned in selftests and becomes world state. span 31, numbers 9 (all of the tree's), libm trig — see hazard register. **Stage-1 conversion area.** |
| engine/crypto | (a) | Ed25519/SHA-2 mod signing. filesystem 34 is key-file IO (b-shaped, but key material). |
| engine/storage | (a) | World persistence/serialization. filesystem 125, std::function 36. A variant serializer breaks world permanence. |
| engine/index | (a) | Spatial index feeding sim queries. unordered_map 6. |
| engine/entity, player, projectile, ai | (a) | Gameplay state. ai: std::function 22, unordered_map 11. |
| engine/net | (a) | Protocol/handshake. span 6 (handshake). |
| engine/systerian | (a) | Certificate-signing codec. span 1. |
| game/content | (a) | Trace component evaluation IS signal semantics. unordered_map 28, unordered_set 10, sort 30. Its std::format describe() surface (67 calls, 22 files) is class (c) at facility level. |
| game/game | (a) | Game tick, signal posts. std::function 153, unordered 25+26, chrono 160. |
| engine/assets | (b) | Loading/decoding. span 17 (public API: image.h, resource_pack.h, texture_registry.h). One seam into procgen (Image::decodeSvg takes std::span). |
| engine/render, render_vk | (b) | Presentation. House rule: render never feeds a determinism hash — with one recorded exception: the trace_bake_cpu goldens pin rendered frames, and the mesher golden pins mesh output. Determinism-adjacent; treat conversions here as hash-sensitive anyway. |
| engine/ui, console, mcp, camera, sprite, texture, subdiv, anim, defrag, script, mods | (b) | Presentation, tooling, glue. |
| engine/audio | (b) | Output path (house rule: audio attenuation is render-class). span 6. |
| engine/input, platform | (b) | OS glue. |
| game/app | (b) | Host/main-loop glue; chrono 108 is presentation timing, not sim time. |
| game/headless, engine/tests, host/, tools/ | (b) | Harnesses and shells. Tests use std::mt19937/uniform_int_distribution for jitter only — the pinned quantity is the resulting hash identity, not the RNG stream. |

## 3. C++20-ism inventory (the sharp edge of the vendor surface)

| Facility | Uses | Files | Where |
|---|---|---|---|
| std::span | 117 | 49 | assets 17, procgen 31, sprite 9, render 4+16(vk), audio 6, net 6, input 3, defrag 8, systerian 1, tests 5, game 10 |
| std::format | 67 | 22 | game/content ONLY (Trace describe). Specs used: `{}` ×223, `{:.1f}` ×1, `{:02x}` ×1, `{:04x}` ×2. No indexed args, no escapes. |
| std::numbers | 9 | 3 | procgen ONLY, and only pi / pi_v<float>. |
| std::erase_if / std::erase | 24 | 8 | assets/texture_registry, render_vk, game/content/signal.cpp, game/game ×3 areas |
| requires clauses | 47 | 20 | input/action.h concept + LithoRoot stream headers + misc |
| concept declarations | 1 | 1 | engine/input `concept InputId` |
| operator<=> (defaulted) | 5 | 3 | assets/mod_manifest.h, texture_registry.h, game ui_textedit.h |
| starts_with / ends_with | 6 | 3 | assets/shader_library.cpp, platform/window_web.cpp, game controls_panel.cpp |
| std::bit_cast, std::endian, std::lerp, std::midpoint | **0** | 0 | Absent from engine/game entirely; they exist only inside LithoRoot's own headers. |
| coroutines, ranges, modules, jthread, consteval/constinit, char8_t | 0 | 0 | Confirmed absent (matches the cleanup audit). |

## 4. Determinism hazard register (what actually threatens the golden hash)

1. **Unordered-container iteration order** — std::unordered_map/set iteration
   order is unspecified and differs across vendor libraries. Sites in (a)
   areas: game/content 28+10, game/game 25+26, engine/world 11, engine/sim
   5+5, engine/index 6, engine/ai 11. Anywhere iteration reaches evaluation
   order or a hash, this is the single largest live hazard. (Mitigation today
   is programmer discipline only.)
2. **libm transcendental variance** — std::sin/cos/pow/atan2 are not correctly
   rounded by the standard; results differ across vendor libms. Procgen uses
   sin 39, cos 40, pow 8, atan2 5 inside hash-pinned generation. The tree
   already pins FP contraction off (litholattice_fp_strict); the functions
   themselves remain vendor property. Registered for a later stage (in-house
   fixed-semantics math); stage 1 does not touch call sites' arithmetic.
3. **std::function in evaluation paths** — type-erased dispatch (sim 27,
   game/game 153, storage 36): allocation and dispatch behavior vary; the
   values don't, but the surface invites accidental captures of mutable state.
4. **std::sort with equal keys** — result order for equal elements is
   implementation-defined (112 uses; game/content 30, render 11). Only a
   hazard where order reaches a hash; flagged per-site in later stages.
5. **std::format float rendering** — currently exactly one float site
   ({:.1f}, sound_components note frequency) and it is class (c). The integer
   hex specs ({:02x}/{:04x}) are exact by construction in the replacement.
6. **Wall clock near sim** — std::chrono is everywhere (sim 46, game/game 160);
   the Timing Handshake's discipline keeps wall time out of tick state.
   Registered as an audit item for the sim stage, not a stage-1 change.

## 5. Stage-1 facility mapping (authored in engine/src/core)

| Vendor facility | In-house replacement | Header |
|---|---|---|
| std::span<T> (dynamic extent) | `litholattice::View<T>` | core/view.h |
| std::numbers::pi, pi_v<T> | `litholattice::constants::pi`, `pi_v<T>` | core/constants.h |
| std::format (tree's used subset) | `litholattice::format(...)` | core/format.h |
| std::erase_if | `litholattice::eraseIf(c, pred)` | core/erase.h |
| std::bit_cast, std::endian, byte swap | `litholattice::bitCast`, `Endian`, `hostEndian`, `byteSwap` | core/bitcast.h |
| std::lerp, std::midpoint | `litholattice::lerp`, `midpoint` | core/numeric.h |

Design rules (house doctrine, following core/bitops.h precedent): header-only,
constexpr where the original was, value-exact with the expression replaced,
minimal surface — only what the tree actually uses; each facility adopted only
where a differential test against the vendor original passes
(tools/nostd_diff_test.cpp, same pattern as tools/bitops_diff_test.cpp).

## 6. Stage-1 conversion choice: engine/src/procgen

Procgen is where the stage-1 facilities sit inside determinism-critical code
whose every output is already hash-pinned (procgen selftest goldens, e.g. the
ruins default-mode hash 0x2e9e952b805f5a1c; chunk-hash identity checks), and
whose outputs become world state — so a conversion error cannot pass silently.
Its span/numbers surface is fully self-contained: no file outside procgen
names PointsView, INoise::sampleBatch, or the graph eval signatures (verified
by census grep), so the area converts without reaching into another crew's
files. Exactly one boundary seam remains after conversion, recorded here rather
than hidden: `litho_formula_2d.cpp` constructs one std::span at the call into
assets' `Image::decodeSvg(std::span<const uint8_t>)` — assets is a stage-2
area; the seam closes when assets converts.
