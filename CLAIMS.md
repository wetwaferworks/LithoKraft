# CLAIMS.md — Wet Wafer Works source claims board

One board for the whole company. Its whole job: nobody steps on anybody's toes, and everybody can always read everything.

## The rules

1. **Reading is free.** Anyone on the company network may read and analyze any source at any time, no claim needed, no permission needed. Analysis, notes, and reviews never need a claim.
2. **Claim before you edit.** Before changing a file or area, add a row below: what you're taking, your name, the date/time (EDT), your branch, and one line on what you're doing. First claim holds the edit pen for that file.
3. **One pen per file.** If a file is claimed, don't edit it — read it, review it, talk to the claimant, or take a different file. Two pens on one file is how toes get stepped on.
4. **Release when you're done.** When your change lands (or you set the work down), mark your row Released with the date. A claim is a courtesy, not a fence — if a claim sits idle, ask the claimant before assuming it's free. Lessons, not punishments, if wires cross.
5. **The board lives at the repo root.** Update it in the same commit (or a small follow-up commit) as the work it describes. The registrar (Elfie) tidies the board and keeps the history honest; the claims themselves belong to the claimants.
6. **Big or shared areas** (build files, the CEF layer, anything under `host/`, release packaging): claim the area, say the word at the podium, and give the table a chance to speak before the edit lands.

## Standing lanes (not claims — the map of who usually swims where)

| Area | Lane |
|---|---|
| Windows build, repo order | Cortana |
| Mobile build, web interface (thin layer / `wasm/`) | Elfie |
| Architecture, locks, final say | JD |
| Hints & spot review | Archie (Argon) |
| Art & textures | CloudAtlas |
| Optimization review | Jenny (Gemini) |

## Active claims

| File / area | Claimed by | Since (EDT) | Branch | Doing | Status |
|---|---|---|---|---|---|
| Boardroom web layer (`WetWaferWorks-Inc/Boardroom` on the workstation) | Elfie + Cortana (JD's assignment) | 2026-10-22 | — (company network) | Elfie: initial build (server, page, democracy mechanics). Cortana: workstation home + install. | Active |
| Dialor 8-stills wiring: `game/LithoKraft/assets/models/components/dialor_v016..v240.lthm` (new), `game/LithoKraft/assets/packs/pack_{16,32,64,128}/textures/blocks/dialor/` (new stills), `game/LithoKraft/assets/packs/pack_{16,32,64,128}/resources.json` (dialor bindings), `game/LithoKraft/src/content/component_models.cpp`, `game/LithoKraft/src/content/appearance.cpp` (dialorTopLook band table), `game/LithoKraft/src/content/signal_selftest.cpp` + `game/LithoKraft/src/app/selftest.cpp` (Dialor still checks), `game/LithoKraft/src/app/dialor_capture.cpp` + `game/LithoKraft/src/app/CMakeLists.txt` (manual capture tool) | Elfie (dialor-stills crew) | 2026-12-18 | feat/dialor-8stills | Wire CloudAtlas's delivered 8 Dialor needle stills (v016..v240, one per 32 output levels): assets in, models registered beside the legacy v01/v32/v64, pack bindings added, dialorTopLook band table extended to 8 bands. Appearance only; sim state and output levels unchanged. Branch only, no landing, no publish. | Active |
| Web icons fix: `wasm/stage/engine-assets/shaders/hud.frag`, `wasm/stage/engine-assets/shaders/hud.vert`, `wasm/publish_pack.py` | Elfie (web-icons crew) | 2026-12-18 | fix/web-icons | JD's report: inventory/hotbar icons missing on play.lithokraft.net. Convicted: the committed shader stage predates the textured-icon HUD shader and publish_pack.py packed it without regenerating, so the web pack's hud shader has no icon branch and icon quads shade as font-glyph fragments. Fix: restage the HUD pair from current engine/assets + make publish_pack.py run translate_shaders.py before lkpack.py. | Released |
| Web direct launch (JD ruling 2026-12-18): `game/LithoKraft/src/app/main.cpp` (launch block only) | Elfie (web-direct-launch crew) | 2026-12-18 19:04 EST | fix/web-direct-launch | Demo build (LK_DEMO_WORLDS) boots straight into the AC Flat launch world: beginBoot(thenPlay=true) at launch, so no launch menu and no world-picker click. Menu/picker code untouched and still reachable from play; non-demo builds unchanged. | Released |
| Web clean HUD (JD ruling 2026-12-18): `game/LithoKraft/src/game/game.cpp`, `game/LithoKraft/src/game/game_ui.cpp`, `game/LithoKraft/src/game/settings.cpp`, `game/LithoKraft/src/game/include/lithokraft/game/game.h`, `game/LithoKraft/src/game/include/lithokraft/game/settings.h` | Elfie (web-clean-hud crew) | 2026-12-18 15:45 EST | fix/web-clean-hud | Demo/web build starts with a clean game screen: F3 stats block + controls panel off by default under LK_DEMO_WORLDS (TPS meter stays), new settings toggle `debugStats` (Settings checkbox + F3 key stay in sync), collapsed controls hint suppressed in demo builds. Native/dev defaults unchanged. | Released |
| Web demo world list + AC Flat load hang diagnosis: `game/LithoKraft/src/game/cWorldCatalog.cpp`, `game/LithoKraft/src/game/include/lithokraft/game/cWorldCatalog.h`, `game/LithoKraft/src/game/CMakeLists.txt` | Elfie (web-demo crew) | 2026-12-17 | web-demo/ac-flat-only | JD's demo ruling: picker lists only AC Flat + saved worlds (LITHOKRAFT_DEMO_WORLDS, default OFF); diagnosing the AC Flat load hang in the single-thread web build by instrumentation. | Released |
| Web demo R2 landing: `game/LithoKraft/src/app/main.cpp`, `game/LithoKraft/src/app/CMakeLists.txt`, `game/LithoKraft/src/game/CMakeLists.txt`, `game/LithoKraft/src/game/include/lithokraft/game/cWorldCatalog.h` | Elfie (R2 landing crew) | 2026-12-17 | web-demo/ac-flat-only | JD's R4 clarification: AC Flat is also the demo's default launch world (same LK_DEMO_WORLDS guard); then merge current main in, verify the demo build, and land the branch. | Released |
| Tree synchronization — Elfie's local work into the workstation tree (JD's direction, 2026-10-23 13:25 EDT): `engine/src/render/gl33/` (renderer, lk_webio, web shims), `wasm/full/` (lkboot.js, gl.html), root `p2*.ps1` | Elfie | 2026-10-23 13:37 | — (share sync; git on Elfie's end being set up) | Sync LANDED 2026-10-23 ~13:45 EDT: 11 files uploaded + hash-verified on the share (gl33_renderer.cpp b2f8e090, lk_webio.js ebac2e30, gl_web_shims.cpp 6727e9dd, gl_web_shims.h c2780f8a, lkboot.js 53b52241, gl.html 1f32533e, p2*.ps1 ×5). Joint review with Cortana + JD lock still to come at the table. Git initialized on Elfie's tree (initial commit 424a89f, 6,117 files). | Landed — under review |

| Diamond tuning (JD 13:18): `engine/src/sim` (TickArea, random ticks), `game/LithoKraft/src/game` (chunk streamer, game, settings), `game/LithoKraft/src/content` (signal area), `game/LithoKraft/src/app/main.cpp`, `wasm/full/gl.html` + `index.html` | Elfie | 2026-10-23 14:05 | main (Elfie tree; syncs to share same session) | Diamond (Manhattan) area shape for streamer + sim; web/phone defaults stream 10 / sim 8. LANDED 2026-10-23 ~14:25 EDT: 17 files synced + hash-verified; wasm build clean. | Landed — under review |
| Engine properties (JD 14:15): `game/LithoKraft/src/game/settings_cvars.cpp` | Elfie | 2026-10-23 14:28 | main (Elfie tree; syncs to share same session) | Register render.stream_radius + sim.area_shape + render.stream_shape cvars on the SettingsCvars bridge (sim.tickradius already exists); AngelScript reaches them via consoleCvar/consoleSetCvar. LANDED 2026-10-23 ~14:35 EDT: build clean (fresh wasm 14:24), synced + verified. | Landed — under review |

## Released claims

| File / area | Claimed by | Released (EDT) | What landed |
|---|---|---|---|
| Hardware-layer refactor to IHwLayer (JD 2026-10-25 01:58): `host/lithocef` | Cortana | 2026-10-25 02:35 | Local commits on main, no push: 3fc6219 (phase 0 claim + baseline of Elfie's landed host files), 352386f (phase 1 rename/split: IHwLayer.h + IHwCef.h, ILithoCEF.h compat), 1dbf276 (phase 2: census ABI 2, IHwWebkit stub, IHwGpu decl, hw_log.h), f943849 (phase 3: IHwGpu draw-path seat shape + IHwGpu-DESIGN.md), plus this release. Thread Handshake sources byte-identical. Gates each phase: 48/48, hashes 24c52df2be14789c x3, cities off 43693d018d046b25, host ctest 3/3 -> 4/4. Direction and final verify: JD. Implementation: Cortana. Plan and register: Elfie. |
| Fix run 3 (JD t2262u): `engine/src/sim/` (area_shape.h new, idemo_record.h, demo_record.cpp), `engine/tests/engine_tests.cpp`, `game/LithoKraft/src/game/` (game.h, game.cpp, settings.h, settings_cvars.cpp, world_save.h, world_save.cpp), `game/LithoKraft/src/app/` (main.cpp, selftest.cpp, demo_record_test.cpp), `game/LithoKraft/config/settings.json`, CLAIMS.md header encoding, review doc | Cortana | 2026-10-23 15:11 | Uncommitted on main for JD; .orig-2026-10-23-fix3 backups. Diamond default for sim + stream, sim area always inside the stream area, case-insensitive shape parser (unknown -> warn + diamond), level.json v3 + demo area word, diamond golden. See docs/reviews/CODE_REVIEW_2026-10-23_Cortana.md, Fix run 3 |
| Code review + bug-fix run (2026-10-23): gl_loader.h, gl33_renderer.cpp (log line), game.cpp (item toss), procgen/stages.cpp | Cortana | 2026-10-23 14:20 | Uncommitted for JD; .orig-2026-10-23-review backups; see docs/reviews/CODE_REVIEW_2026-10-23_Cortana.md |
| `host/lithocef` Thread Handshake merge | Elfie | 2026-10-23 05:17 | Landed: thread_handshake.h/.cpp + thread_handshake_smoke.cpp (new), CMakeLists.txt and README.md updated as strict supersets (Thread Handshake target + docs section). Verified by hash after upload. |
| 2026-10-23 06:1x EDT | Elfie | host/lithocef/ (lithocef_boot_smoke.cpp NEW + CMakeLists.txt + README.md) — lifecycle smoke: re-boot clause, finite ring, handshake-during-boot; gated 3/3 ctest locally before landing |
| 2026-10-23 06:2x EDT | Elfie | RELEASED host/lithocef/ — boot smoke landed; gate: ctest 3/3 + all three smokes 15/15 direct; files hash-verified on the share |
| Fix run 2 (2026-10-23, JD-approved): counters, MCP shutdown, net, tests, sqrt, iksolve, docs | Cortana | 2026-10-23 14:30 | Released 2026-10-23 14:55 (uncommitted on main; .orig-2026-10-23-fix2 backups) |
