// Boot / loading screen: see cBootScreen.h. 2026-11-19 (JD): the engine's litho_gui BootWindow as
// the game window's loading screen.
#include "lithokraft/game/cBootScreen.h"
#include <algorithm>
#include <memory>
#include <utility>

namespace lithokraft {

void cBootScreen::open(ui::cUiRoot& root, float k, const std::string& title, const std::string& status,
                       std::function<void()> onDone) {
  if (popup_) return;
  k = std::max(1.f, k);
  onDone_ = std::move(onDone);
  done_ = fired_ = false;
  log_.clear();
  logRows_.clear();
  auto popup = std::make_unique<lithogui::Popup>("boot-screen", lithogui::Popup::Flavor::Modal);
  auto frame = std::make_unique<lithogui::Frame>("boot-frame", 1280.0f, 720.0f);
  frame->anchors = lithogui::ANCHOR_LEFT | lithogui::ANCHOR_RIGHT | lithogui::ANCHOR_TOP | lithogui::ANCHOR_BOTTOM;
  auto win = std::make_unique<lithogui::BootWindow>("boot-window", title);
  win->setStatusText(status);
  win->setReadyText("READY");
  // Game-window fit (the theme's title bar is taller than the standalone demo's): the content
  // column starts under the title bar, and the window is opaque over the menu.
  const lithogui::Style& st = root.gui().style();
  win->padding.t = st.titleBarHeight + 2.0f * lithogui::Window::kTitleBarPad;
  win->setBackground(lithogui::Color{st.windowBg.r, st.windowBg.g, st.windowBg.b, 1.0f});
  window_ = win.get();
  // The boot log rides BootWindow's own column panel (status, bar, percent, then these rows).
  if (lithogui::Widget* panel = window_->statusLabel() ? window_->statusLabel()->parent() : nullptr) {
    for (int i = 0; i < kLogRows; ++i) {
      auto row = std::make_unique<lithogui::Label>("boot-log-" + std::to_string(i), "");
      row->setTextAlign(lithogui::TextAlign::Left);
      logRows_.push_back(row.get());
      panel->addChild(std::move(row));
    }
  }
  frame_ = frame.get();
  frame->addChild(std::move(win));
  popup->addChild(std::move(frame));
  popup->onClose = [this](lithogui::Popup&) {
    popup_ = nullptr; frame_ = nullptr; window_ = nullptr; logRows_.clear();
    done_ = true;  // Escape skips the boot screen: the game carries on as if it completed
  };
  window_->onBootComplete = [this](lithogui::BootWindow&) { done_ = true; };
  popup_ = popup.get();
  placedW_ = placedH_ = placedK_ = 0.f;
  place(root, k);
  root.pushModal(std::move(popup));
  place(root, k);
}

void cBootScreen::place(ui::cUiRoot& root, float k) {
  if (!popup_ || !frame_ || !window_) return;
  const lithogui::Rect vp = root.root().rect();
  const float w = vp.w > 0.f ? vp.w : 1280.f, h = vp.h > 0.f ? vp.h : 720.f;
  frame_->setDesignSize(w / k, h / k);
  // The window expands into the whole design area; a viewport change re-targets it.
  window_->setTargetRect({0.f, 0.f, w / k, h / k});
  popup_->layout({vp.x, vp.y, w, h}, root.gui().style());
  placedW_ = w; placedH_ = h; placedK_ = k;
  root.touchPaint();
}

void cBootScreen::setProgress(float f) {
  if (!window_) return;
  if (f != window_->progress()) window_->setProgress(f);
}

float cBootScreen::progress() const { return window_ ? window_->progress() : 1.f; }

void cBootScreen::setStatus(const std::string& status) {
  if (window_) window_->setStatusText(status);
}

void cBootScreen::log(const std::string& line) {
  log_.push_back(line);
  refreshLog();
}

void cBootScreen::updateLastLog(const std::string& line) {
  if (log_.empty()) log_.push_back(line);
  else log_.back() = line;
  refreshLog();
}

void cBootScreen::refreshLog() {
  const size_t n = logRows_.size();
  const size_t first = log_.size() > n ? log_.size() - n : 0;
  for (size_t i = 0; i < n; ++i) logRows_[i]->setText(first + i < log_.size() ? log_[first + i] : std::string());
}

void cBootScreen::tick(ui::cUiRoot& root, float k, float dt) {
  if (popup_ && window_) {
    k = std::max(1.f, k);
    const lithogui::Rect vp = root.root().rect();
    if (vp.w != placedW_ || vp.h != placedH_ || k != placedK_) place(root, k);
    window_->tick(dt);  // re-lays itself out at the current stage frame
    root.touchPaint();  // progress / animation are paint output the facade cannot see
  }
  if (done_ && !fired_) {
    fired_ = true;
    if (popup_) popup_->close();
    const std::function<void()> fn = std::move(onDone_);
    onDone_ = nullptr;
    if (fn) fn();
  }
}

void cBootScreen::close() {
  if (popup_) popup_->close();
}

}  // namespace lithokraft
