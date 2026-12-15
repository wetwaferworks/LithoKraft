# Build counters and public versions (JD, 2026-10-23, fix run 2; cleanup pass 2026-12-15)

| Module | Counter file (rolling) | Public version file | Who writes it |
|---|---|---|---|
| Litho Engine | `BUILD_COUNTER.txt` = `0.0.0.0.0.0.1.22` (8-wheel, label "Litho Engine", so it reads "Litho Engine 0.0.0.0.0.0.1.22") | (the counter is the version) | **A person only.** Builds run `tools/build_counter.py --no-bump`, which writes the header and nothing else. `-DLL_ENGINE_COUNTER_BUMP=ON` opts back in. |
| LithoKraft | `LITHOKRAFT_BUILD_COUNTER.txt` (a plain decimal that goes up by 1 on each game build) | `LITHOKRAFT_VERSION.txt` = `Alpha 0.0.3.13` | `game/LithoKraft/cmake/bump_build_counter.cmake` |

The generated header defines `LITHOKRAFT_BUILD_NUMBER`, `LITHOKRAFT_PUBLIC_VERSION` and `LITHOKRAFT_ALPHA_VERSION` ("<public> build N"). You can change the public label without touching the counter.

## Canonical values (JD ruling, 2026-12-15)

- Engine rolling counter: **0.0.0.0.0.0.1.22**, carried in the tracked `BUILD_COUNTER.txt` at the tree root. That file is the single source of truth; builds read it (`--no-bump`) and never write it.
- LithoKraft public Alpha: **0.0.3.13**, carried in `LITHOKRAFT_VERSION.txt` (the shipped wasm/full bundle's stamp; JD weighed 0.0.1 and 0.0.3.20 and chose 0.0.3.13). Versions are kept as found and incremented from here; nothing is renumbered.
- Earlier scattered records are history, not rivals: `0.0.0.0.0.0.1.9` (shipped wasm/full bundle stamp, build 73), `0.0.0.0.0.0.1.16` (Build 80 snapshot note, Alpha 0.0.3.20), `0.0.0.0.0.0.1.19` (this file's previous entry). The git-history roll commits (1.20 -> 1.21 -> 1.22, JD approved) are the lineage that leads to the canonical value.
- Why this needed repair: the 2026-11-04 sync (commit 7d0c9b6d) deleted the tracked `BUILD_COUNTER.txt` and added a `.gitignore` rule (`BUILD_COUNTER*`) that kept every later checkout from tracking it again, so each fresh clone silently reseeded the counter from zero (a fresh build's generated header read 0.0.0.0.0.0.0.0). Repaired in the 2026-12-15 cleanup pass: the ignore rule now covers only the script's temp files, and `BUILD_COUNTER.txt` is tracked again at 0.0.0.0.0.0.1.22.
- Still open (JD to confirm): the LithoKraft build counter's current decimal value. Its file is not tracked and does not exist in a fresh checkout, so a game build in a fresh tree restarts it at 1. The last value the repo itself evidences is **63** (rolled with engine 1.22, commit eecc48b8: "LithoKraft 0.0.0.62 -> 0.0.0.63"). It was NOT seeded at 63 in the cleanup pass, because a wrong seed rolls the odometer backward; JD's confirmed value is needed first.

## Rules for new modules
- Name the counter `<MODULE>_BUILD_COUNTER.txt` and the label file `<MODULE>_VERSION.txt`. The counter is a plain rolling decimal.
- A name must never match another counter if you ignore case (Windows file names are case-insensitive). The game's bump script stops with FATAL_ERROR on a name that equals `build_counter.txt`.
- No build may write `BUILD_COUNTER.txt`. Verified 2026-10-23 with a Windows Release build of the scratch tree: the file and its log were unchanged.
- ILithoGui has no counter yet. Add one by following these rules.
