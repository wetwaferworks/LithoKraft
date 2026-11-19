// World picker (2026-10-30, JD): the launch menu's Play opens this dialog.
//
// 2026-11-19 (JD: "use the boot loading screen and file menu picker screen as the new system for the
// engine ... rebuild the GUI structure for the game window"): the picker is now the Litho GUI file
// picker layout, composed ONLY from the engine's existing litho_gui widgets (lithogui::Popup,
// Frame, Window, Panel, Label, Button, TextField, ListBox, VirtualList) - no widget is
// re-implemented here and nothing is copied from the standalone web demo. Layout, after the Litho
// GUI "Open File" screen:
//
//   [Open World ................................................ title bar ]
//   [Refresh] [Open folder...]  <saves folder path>                  Ready
//   Filter [______________________________________________________________]
//   | Places        | Name                    Kind             Modified | Spawns        |
//   | All worlds    | AC Flat                 Built-in, saved  2026-... | World spawn   |
//   | Built-in      | ALU Stress 128          Saved world      2026-... | ...           |
//   | Saved         | ...                                                |               |
//   |               |                    N worlds                        |               |
//   World: <selected world>                                      [Cancel] [Open]
//
// Rows: every cWorldCatalog world (built-in flags, AC Flat included) plus every world folder under
// <data root>/saves (cWorldCatalog::listWorlds), so copied-in saves such as the ALU Stress worlds
// show up. Picking a catalog world goes through the same PickFn as before (catalog flags,
// in-process load); a folder world goes through PickFolderFn (Game::requestWorldLoadFolder, the
// world_load <folder> path). The current world also offers "Continue here".
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "lithokraft/game/ui_widgets.h"
#include "lithokraft/game/cWorldCatalog.h"

namespace lithokraft {

class cWorldPicker final {
 public:
  /// world = catalog index; spawn = "" (continue here), "spawn" (world default) or a named spawn.
  using PickFn = std::function<void(int world, const std::string& spawn)>;
  /// A folder world under the saves folder: folder path; spawn as above ("" = continue here).
  using PickFolderFn = std::function<void(const std::string& folder, const std::string& spawn)>;
  /// `onFolder` (2026-10-31, Load World): adds "Open folder..." (the OS folder dialog).
  /// `savesRoot` (2026-11-19): <data root>/saves, scanned for world folders ("" = catalog only).
  /// `currentFolder`: the loaded world's folder when it came from a folder ("" = a catalog world).
  void open(ui::cUiRoot& ui, float k, int currentWorld, std::vector<std::string> currentSpawns, PickFn onPick,
            std::function<void()> onFolder = {}, std::string savesRoot = {}, PickFolderFn onPickFolder = {},
            std::string currentFolder = {});
  bool isOpen() const { return popup_ != nullptr; }
  void close();
  /// Once per frame while open (cheap when closed): filter-field polling (Litho GUI's TextField has
  /// no change callback) and a relayout when the viewport or GUI scale changed.
  void tick(ui::cUiRoot& ui, float k);

  // ---- test seams (game_ui_selftest)
  lithogui::Popup* popupForTest() const { return popup_; }
  lithogui::Window* windowForTest() const { return window_; }
  lithogui::VirtualList* listForTest() const { return list_; }
  lithogui::ListBox* spawnListForTest() const { return spawns_; }
  int visibleRowCount() const { return int(visible_.size()); }
  const cWorldCatalog::Listing* visibleRow(int i) const {
    return i >= 0 && size_t(i) < visible_.size() ? &rows_[visible_[size_t(i)]] : nullptr;
  }
  void selectForTest(int visibleIndex) { select(visibleIndex); }
  /// Activates the selected row with the selected spawn (the Open button).
  void openSelectedForTest() { activate(); }

 private:
  void build(ui::cUiRoot& ui, float k);
  void rescan();
  void refilter();
  void select(int visibleIndex);
  void activate();
  void place(ui::cUiRoot& ui, float k);  ///< size the design frame to viewport / k and lay the popup out
  bool isCurrent(const cWorldCatalog::Listing& l) const;
  std::string rowText(int visibleIndex) const;

  lithogui::Popup* popup_ = nullptr;  ///< owned by the cUiRoot (pushModal); cleared by onClose
  lithogui::Frame* frame_ = nullptr;
  lithogui::Window* window_ = nullptr;
  lithogui::VirtualList* list_ = nullptr;
  lithogui::ListBox* places_ = nullptr;
  lithogui::ListBox* spawns_ = nullptr;
  lithogui::TextField* filter_ = nullptr;
  lithogui::Label* path_ = nullptr;
  lithogui::Label* status_ = nullptr;
  lithogui::Label* count_ = nullptr;
  lithogui::Label* name_ = nullptr;
  ui::cUiRoot* ui_ = nullptr;
  std::vector<cWorldCatalog::Listing> rows_;
  std::vector<size_t> visible_;           ///< indices into rows_ after the place + filter
  std::vector<std::string> spawnKeys_;    ///< parallel to spawns_->items()
  std::string filterText_;
  int place_ = 0;                         ///< 0 all, 1 built-in, 2 saved
  int selected_ = -1;                     ///< visible index
  int current_ = -1;
  std::string currentFolder_;
  std::string savesRoot_;
  float k_ = 1.f;
  float placedW_ = 0.f, placedH_ = 0.f, placedK_ = 0.f;
  std::vector<std::string> currentSpawns_;
  PickFn onPick_;
  PickFolderFn onPickFolder_;
  std::function<void()> onFolder_;
};

}  // namespace lithokraft
