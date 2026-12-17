// World catalog (2026-10-30, JD): every world the launch menu's world picker can open, the command-line
// flags that build it, and its named spawns (the /tp marks the world's build code registers). Picking a
// different world loads it in-process from that world's flags (+ --spawn <name>; Archie Phase 2,
// JD 2026-11-04: no relaunch); the existing flags and desktop shortcuts keep working unchanged.
#pragma once
#include <string>
#include <vector>

namespace lithokraft {

class cWorldCatalog final {
 public:
  struct Entry {
    std::string id, title;
    std::vector<std::string> args;    ///< command-line flags that build this world
    std::vector<std::string> spawns;  ///< "spawn" (world default) first, then named spawns
  };

  /// 2026-11-19 (JD: Litho GUI shell): one row of the world picker - a catalog world (plus its own
  /// save folder when it persists) or a world folder found under <data root>/saves (the ALU worlds,
  /// copied-in saves, ...). Display data only: nothing here reads world contents.
  struct Listing {
    int catalog = -1;                 ///< catalog index; -1 = a folder world (loads via its folder)
    std::string id, title;
    std::string folder;               ///< save folder on disk ("" = rebuilt every launch / none yet)
    std::string kind;                 ///< "Built-in" | "Built-in, saved" | "Saved world"
    std::string modified;             ///< "YYYY-MM-DD HH:MM" (local) of the folder's newest top-level entry
    std::vector<std::string> spawns;  ///< catalog spawns; folder worlds: {"spawn"} (named marks read on select)
  };

  static const cWorldCatalog& instance();
  /// The catalog (catalog order) followed by every folder directly under `savesRoot` that looks like
  /// a world (cWorldConfigBuilder::looksLikeWorld) and is not a catalog world's own save folder,
  /// sorted by name. Directory entries and file times only. Missing / unreadable root: catalog only.
  /// Demo builds (LK_DEMO_WORLDS, 2026-12-17 JD): the catalog part lists only AC Flat; the saved
  /// folder part is unchanged, so saved worlds still list and load. AC Flat is also the demo's
  /// default launch world (see the LK_DEMO_WORLDS guard in src/app/main.cpp).
  std::vector<Listing> listWorlds(const std::string& savesRoot) const;
  /// The folder name a catalog world persists to under <data root>/saves ("" = never saved).
  static std::string saveFolderFor(const std::string& id);
  const std::vector<Entry>& entries() const { return entries_; }
  /// Index of the world a launch with these settings builds, or -1 (a bench scene not in the list).
  int indexFor(const std::string& benchScene, const std::string& dimension, bool examples) const;

 private:
  cWorldCatalog();
  std::vector<Entry> entries_;
};

}  // namespace lithokraft