// 2026-10-16 (JD): the only file that includes the per-build generated header, so a build bump
// recompiles just this translation unit.
#include "lithokraft/game/build_version.h"
#include "lithokraft_build_counter.h"
#ifndef LITHOKRAFT_COMMIT
#define LITHOKRAFT_COMMIT "nogit"
#endif

namespace lithokraft {
const char* buildVersion() { return LITHOKRAFT_ALPHA_VERSION; }
const char* gameCounter() { return LITHOKRAFT_GAME_COUNTER; }
std::string buildInfo() {
#ifdef NDEBUG
  const char* type = "Release";
#elif defined(LK_DEBUGOPT)
  const char* type = "DebugOpt";  // 2026-10-25: optimised, debug logging kept
#else
  const char* type = "Debug";
#endif
  // 2026-12-04 L5 (JD: the HUD said e7b989ca / Dec 3 on the L4 exe): the stamp names the signal width, so a U8 build reads
  // "DebugOpt U8". The commit and the time are only true if this file is recompiled every build: the build driver (bk.py)
  // always recompiles it and passes the current HEAD as LITHOKRAFT_COMMIT (a CMake configure pins the hash it saw).
#if defined(LK_SIGNAL_U8) && LK_SIGNAL_U8
  const char* width = " U8";
#else
  const char* width = "";
#endif
  return std::string("LithoKraft ") + LITHOKRAFT_GAME_COUNTER + " | " + LITHOKRAFT_ALPHA_VERSION + " (" + LITHOKRAFT_COMMIT + ") " + type + width + " built " + __DATE__ + " " + __TIME__;
}
}  // namespace lithokraft
