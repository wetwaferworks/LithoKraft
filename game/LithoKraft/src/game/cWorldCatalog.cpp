// World catalog: see cWorldCatalog.h. 2026-10-30 (JD).
#include "lithokraft/game/cWorldCatalog.h"
#include "lithokraft/content/component_test_world.h"  // 2026-11-12 (JD): Component Test spawns
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include "lithokraft/game/cWorldConfigBuilder.h"  // looksLikeWorld (2026-11-19 world picker scan)

namespace lithokraft {

cWorldCatalog::cWorldCatalog() {
  const std::vector<std::string> examples{"spawn", "testarea", "stand", "screen16", "grove", "display", "framebuffer",
                                          "fb-wall", "wall-pixel", "pattern", "sawtooth", "redirector", "litho",
                                          "circuits", "wire-torture", "clocks", "pixel-display"};
  std::vector<std::string> bolt{"spawn", "lab"};
  for (int i = 1; i <= 10; ++i) bolt.push_back("b" + std::to_string(i));
  for (int i = 1; i <= 9; ++i) bolt.push_back("a" + std::to_string(i));
  bolt.push_back("r0"); bolt.push_back("hud");
  entries_ = {
      {"default", "Default world", {}, {"spawn"}},
      {"testworld", "Test World", {"--test-world"}, {"spawn", "testarea", "grove"}},
      {"testworld-examples", "Test World + Examples", {"--test-world-examples"}, examples},
      {"wire-torture", "Wire Torture", {"--bench-scene", "wire-torture"}, {"spawn"}},
      {"flatlab", "Flat Lab (Trace)", {"--flat-lab"}, examples},
      {"boltlab", "Bolt PCHIE Lab", {"--bolt-lab"}, bolt},
      // 2026-11-12 (JD t5296u): "call it component test, and put it in the menu". One spawn per pad.
      {"component-test", "Component Test", {"--component-test"}, cComponentTestWorld::spawnIds()},
      // 2026-11-19 (JD): "Put it on the main menu. As A C flat." Aluminum / copper chunk checkerboard.
      {"ac-flat", "AC Flat", {"--ac-flat"}, {"spawn"}},
  };
}

const cWorldCatalog& cWorldCatalog::instance() {
  static const cWorldCatalog c;
  return c;
}

int cWorldCatalog::indexFor(const std::string& benchScene, const std::string& dimension, bool examples) const {
  std::string id;
  if (benchScene == "boltlab") id = "boltlab";
  else if (benchScene == "componenttest") id = "component-test";
  else if (benchScene == "acflat") id = "ac-flat";
  else if (benchScene == "testworld" && dimension == "flatlab") id = "flatlab";
  else if (benchScene == "testworld") id = examples ? "testworld-examples" : "testworld";
  else if (benchScene == "wire-torture") id = "wire-torture";
  else if (benchScene == "default" && dimension == "wafer") id = "default";
  for (size_t i = 0; i < entries_.size(); ++i)
    if (entries_[i].id == id) return int(i);
  return -1;
}

// 2026-11-19 (JD: Litho GUI shell, world picker scans the saves folder). The names match the
// launch rules in main.cpp / cWorldConfigBuilder (<data root>/saves/<name>).
std::string cWorldCatalog::saveFolderFor(const std::string& id) {
  if (id == "default") return "world";
  if (id == "testworld" || id == "testworld-examples" || id == "flatlab" || id == "component-test" || id == "ac-flat") return id;
  return "";  // boltlab / wire-torture: rebuilt every launch, never saved
}

namespace {
// "YYYY-MM-DD HH:MM" in local time for the newest top-level entry of `dir` ("" when none).
std::string newestStamp(const std::filesystem::path& dir) {
  namespace fs = std::filesystem;
  std::error_code ec;
  bool any = false;
  fs::file_time_type newest{};
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code tec;
    const fs::file_time_type t = it->last_write_time(tec);
    if (tec) continue;
    if (!any || t > newest) newest = t;
    any = true;
  }
  if (!any) return "";
  // file_time_type -> system_clock without C++20 clock_cast (MSVC / libstdc++ both): shift by "now".
  const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
      newest - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
  const std::time_t tt = std::chrono::system_clock::to_time_t(sys);
  std::tm tmv{};
#if defined(_WIN32)
  localtime_s(&tmv, &tt);
#else
  localtime_r(&tt, &tmv);
#endif
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmv);
  return buf;
}
}  // namespace

std::vector<cWorldCatalog::Listing> cWorldCatalog::listWorlds(const std::string& savesRoot) const {
  namespace fs = std::filesystem;
  std::vector<Listing> out;
  std::error_code ec;
  const fs::path root(savesRoot);
  const bool haveRoot = !savesRoot.empty() && fs::is_directory(root, ec);
  for (size_t i = 0; i < entries_.size(); ++i) {
    const Entry& e = entries_[i];
#if defined(LK_DEMO_WORLDS)
    // 2026-12-17 (JD, web demo ruling): in the demo build the picker lists only AC Flat from
    // the catalog; the other catalog worlds are debug worlds. The catalog itself is unchanged
    // (console world_load, bench scenes and the native build keep every world), and the saved
    // world folders scanned below still list, so saving and reopening other worlds keeps
    // working. Nothing here touches save data: an unlisted world's folder is left exactly as
    // it is on disk (it is also skipped by the folder scan, as a catalog world's own folder).
    if (e.id != "ac-flat") continue;
#endif
    Listing l;
    l.catalog = int(i);
    l.id = e.id;
    l.title = e.title;
    l.spawns = e.spawns;
    l.kind = "Built-in";
    const std::string sub = saveFolderFor(e.id);
    if (haveRoot && !sub.empty()) {
      const fs::path p = root / sub;
      if (cWorldConfigBuilder::looksLikeWorld(p.string())) {
        l.folder = p.lexically_normal().string();
        l.kind = "Built-in, saved";
        l.modified = newestStamp(p);
      }
    }
    out.push_back(std::move(l));
  }
  if (!haveRoot) return out;
  std::vector<Listing> folders;
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code dec;
    if (!it->is_directory(dec) || dec) continue;
    const std::string name = it->path().filename().string();
    bool reserved = false;
    for (const Entry& e : entries_)
      if (!saveFolderFor(e.id).empty() && saveFolderFor(e.id) == name) reserved = true;
    if (reserved || !cWorldConfigBuilder::looksLikeWorld(it->path().string())) continue;
    Listing l;
    l.id = name;
    l.title = name;
    l.folder = it->path().lexically_normal().string();
    l.kind = "Saved world";
    l.modified = newestStamp(it->path());
    l.spawns = {"spawn"};
    folders.push_back(std::move(l));
  }
  std::sort(folders.begin(), folders.end(), [](const Listing& a, const Listing& b) { return a.title < b.title; });
  for (Listing& l : folders) out.push_back(std::move(l));
  return out;
}

}  // namespace lithokraft
