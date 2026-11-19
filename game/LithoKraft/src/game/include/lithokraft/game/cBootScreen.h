// Boot / loading screen of the game window (2026-11-19, JD: "use the boot loading screen and file
// menu picker screen as the new system for the engine. Don't re-implement any of this ... rebuild
// the GUI structure for the game window").
//
// This hosts the engine's own lithogui::BootWindow (litho_gui.h: the animated loading window -
// status line, ProgressBar, percent readout, Loading -> Complete -> Expanding -> Done) inside a
// Modal lithogui::Popup on the game's cUiRoot, in a Frame whose design size is viewport / GUI
// scale. Nothing here draws or animates by itself: BootWindow does, driven by tick(dt) from the
// game loop (Litho GUI never reads a clock). The boot log under the bar is plain lithogui::Label
// rows added to BootWindow's own panel (the Litho GUI boot scene's "LithoSys ...... OK" list).
//
// The game feeds real progress (the spawn stream footprint's resident columns; see
// Game::tickBoot). When the window reaches Done (or the player presses Escape, which the context
// treats as closing the modal) onDone fires once, from tick().
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "lithokraft/game/ui_widgets.h"

namespace lithokraft {

class cBootScreen final {
 public:
  /// Opens the boot window over everything. `title`: the window's title bar ("LithoKraft");
  /// `status`: the loading line (shown upper-case by convention, e.g. "LOADING THE WAFER").
  void open(ui::cUiRoot& ui, float k, const std::string& title, const std::string& status, std::function<void()> onDone);
  bool isOpen() const { return popup_ != nullptr; }
  /// Shell-fed progress 0..1 (BootWindow clamps; it leaves Loading only at exactly 1).
  void setProgress(float f);
  float progress() const;
  void setStatus(const std::string& status);
  /// Appends a boot-log row ("Columns ........ OK"); the newest kLogRows stay visible.
  void log(const std::string& line);
  /// Replaces the newest boot-log row (a live counter line).
  void updateLastLog(const std::string& line);
  /// Once per frame: BootWindow::tick(dt), relayout on viewport / scale change, paint invalidation
  /// while anything moves, and the onDone hand-off (after the window reports Done).
  void tick(ui::cUiRoot& ui, float k, float dt);
  void close();

  static constexpr int kLogRows = 3;
  lithogui::BootWindow* windowForTest() const { return window_; }

 private:
  void place(ui::cUiRoot& ui, float k);
  void refreshLog();
  lithogui::Popup* popup_ = nullptr;  ///< owned by the cUiRoot (pushModal); cleared by onClose
  lithogui::Frame* frame_ = nullptr;
  lithogui::BootWindow* window_ = nullptr;
  std::vector<lithogui::Label*> logRows_;
  std::vector<std::string> log_;
  std::function<void()> onDone_;
  bool done_ = false;    ///< BootWindow reported Done (or the modal closed): fire onDone_ from tick
  bool fired_ = false;
  float placedW_ = 0.f, placedH_ = 0.f, placedK_ = 0.f;
};

}  // namespace lithokraft
