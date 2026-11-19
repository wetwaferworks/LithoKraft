// World picker: see cWorldPicker.h. 2026-10-30 (JD); 2026-11-19 (JD) rebuilt on the engine's
// litho_gui widgets in the Litho GUI file-picker layout.
#include "lithokraft/game/cWorldPicker.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <utility>
#include "lithokraft/game/world_save.h"  // readTpMarks: a folder world's named spawns

namespace lithokraft {

namespace {

template <class T, class... A>
T* addTo(lithogui::Widget& parent, A&&... args) {
  auto w = std::make_unique<T>(std::forward<A>(args)...);
  T* raw = w.get();
  parent.addChild(std::move(w));
  return raw;
}

// A transparent layout box (Panel paints panelBg by default; the boxes here are structure only).
lithogui::Panel* box(lithogui::Widget& parent, const std::string& id, lithogui::LayoutDir dir) {
  lithogui::Panel* p = addTo<lithogui::Panel>(parent, id);
  p->dir = dir;
  p->setBackground(lithogui::Color{0, 0, 0, 0});
  return p;
}

lithogui::Label* label(lithogui::Widget& parent, const std::string& id, const std::string& text,
                       lithogui::TextAlign align = lithogui::TextAlign::Left) {
  lithogui::Label* l = addTo<lithogui::Label>(parent, id, text);
  l->setTextAlign(align);
  return l;
}

// Fixed-width text column for the list rows (the HUD draws text on its fixed glyph cell, so
// padded columns line up).
std::string padTo(std::string s, size_t n) {
  if (s.size() > n) s = s.substr(0, n > 1 ? n - 1 : 0) + "~";
  s.resize(n, ' ');
  return s;
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string normPath(const std::string& p) {
  return p.empty() ? p : std::filesystem::path(p).lexically_normal().string();
}

constexpr size_t kNameCol = 26, kKindCol = 17;

}  // namespace

void cWorldPicker::open(ui::cUiRoot& root, float k, int currentWorld, std::vector<std::string> currentSpawns, PickFn onPick,
                        std::function<void()> onFolder, std::string savesRoot, PickFolderFn onPickFolder,
                        std::string currentFolder) {
  if (popup_) return;
  // Validate the caller's world index against the catalog (bug hunt #11): an out-of-range index
  // falls back to 0; an empty catalog shows no catalog rows at all.
  const size_t catSize = cWorldCatalog::instance().entries().size();
  if (currentWorld < 0 || size_t(currentWorld) >= catSize) currentWorld = 0;
  k_ = std::max(1.f, k);
  current_ = currentWorld;
  currentSpawns_ = std::move(currentSpawns);
  onPick_ = std::move(onPick);
  onFolder_ = std::move(onFolder);
  onPickFolder_ = std::move(onPickFolder);
  savesRoot_ = std::move(savesRoot);
  currentFolder_ = normPath(currentFolder);
  place_ = 0;
  filterText_.clear();
  selected_ = -1;
  build(root, k_);
  rescan();
  // Preselect the loaded world (the old picker opened on the current world's spawns).
  int pre = 0;
  for (size_t i = 0; i < visible_.size(); ++i)
    if (isCurrent(rows_[visible_[i]])) { pre = int(i); break; }
  select(pre);
}

void cWorldPicker::build(ui::cUiRoot& root, float k) {
  ui_ = &root;
  const lithogui::Style& st = root.gui().style();
  // Modal popup -> engaged Frame (design size = viewport / GUI scale, so the whole screen scales
  // by k exactly like the facade's own dialogs) -> Window (title bar, trace border) -> body.
  auto popup = std::make_unique<lithogui::Popup>("world-picker", lithogui::Popup::Flavor::Modal);
  popup->setBackground(lithogui::Color{0, 0, 0, 0.55f});  // dim the menu behind the picker
  lithogui::Frame* frame = addTo<lithogui::Frame>(*popup, "world-picker-frame", 1280.0f, 720.0f);
  frame->anchors = lithogui::ANCHOR_LEFT | lithogui::ANCHOR_RIGHT | lithogui::ANCHOR_TOP | lithogui::ANCHOR_BOTTOM;
  lithogui::Window* win = addTo<lithogui::Window>(*frame, "world-picker-window", "Open World");
  win->margin = lithogui::Edges(24.0f);
  win->padding = lithogui::Edges(10.0f);
  win->padding.t = st.titleBarHeight + 2.0f * lithogui::Window::kTitleBarPad + 6.0f;
  win->setBackground(lithogui::Color{st.windowBg.r, st.windowBg.g, st.windowBg.b, 1.0f});  // opaque over the menu
  lithogui::Panel* body = box(*win, "wp-body", lithogui::LayoutDir::Column);
  body->anchors = lithogui::ANCHOR_LEFT | lithogui::ANCHOR_RIGHT | lithogui::ANCHOR_TOP | lithogui::ANCHOR_BOTTOM;

  // Toolbar: Refresh, Open folder..., the saves path, status.
  lithogui::Panel* bar = box(*body, "wp-toolbar", lithogui::LayoutDir::Row);
  bar->fixedH = 30.0f;
  lithogui::Button* refresh = addTo<lithogui::Button>(*bar, "wp-refresh", "Refresh");
  refresh->fixedW = 96.0f;
  refresh->onClick = [this](lithogui::Button&) { rescan(); };
  if (onFolder_) {  // 2026-10-31 (JD, Load World): any world folder on disk
    lithogui::Button* folder = addTo<lithogui::Button>(*bar, "world-folder", "Open folder...");
    folder->fixedW = 160.0f;
    folder->margin.l = 6.0f;
    folder->onClick = [this](lithogui::Button&) {
      const std::function<void()> fn = onFolder_;
      close();
      if (fn) fn();
    };
  }
  path_ = label(*bar, "wp-path", savesRoot_.empty() ? std::string("(no saves folder)") : savesRoot_);
  path_->flex = 1.0f;
  path_->margin.l = 10.0f;
  status_ = label(*bar, "wp-status", "Ready", lithogui::TextAlign::Right);
  status_->fixedW = 150.0f;

  // Filter row.
  lithogui::Panel* frow = box(*body, "wp-filter-row", lithogui::LayoutDir::Row);
  frow->fixedH = 28.0f;
  frow->margin.t = 6.0f;
  label(*frow, "wp-filter-label", "Filter")->fixedW = 64.0f;
  filter_ = addTo<lithogui::TextField>(*frow, "wp-filter");
  filter_->flex = 1.0f;

  // Main row: Places | worlds | spawns.
  lithogui::Panel* main = box(*body, "wp-main", lithogui::LayoutDir::Row);
  main->flex = 1.0f;
  main->margin.t = 6.0f;
  lithogui::Panel* placesCol = box(*main, "wp-places-col", lithogui::LayoutDir::Column);
  placesCol->fixedW = 140.0f;
  label(*placesCol, "wp-places-title", "Places", lithogui::TextAlign::Center)->fixedH = 24.0f;
  places_ = addTo<lithogui::ListBox>(*placesCol, "wp-places");
  places_->flex = 1.0f;
  places_->items() = {"All worlds", "Built-in", "Saved"};
  places_->setSelectedIndex(0);
  places_->onSelect = [this](lithogui::ListBox&, int i) {
    place_ = std::clamp(i, 0, 2);
    refilter();
  };
  lithogui::Panel* filesCol = box(*main, "wp-files-col", lithogui::LayoutDir::Column);
  filesCol->flex = 1.0f;
  filesCol->margin = lithogui::Edges(8.0f, 0.0f);
  label(*filesCol, "wp-header", padTo("Name", kNameCol) + padTo("Kind", kKindCol) + "Modified")->fixedH = 24.0f;
  list_ = addTo<lithogui::VirtualList>(*filesCol, "world-list");
  list_->flex = 1.0f;
  list_->countFn = [this] { return int(visible_.size()); };
  list_->textFn = [this](int i) { return rowText(i); };
  list_->onSelect = [this](lithogui::VirtualList&, int i) { select(i); };
  count_ = label(*filesCol, "wp-count", "0 worlds", lithogui::TextAlign::Center);
  count_->fixedH = 22.0f;
  lithogui::Panel* spawnCol = box(*main, "wp-spawns-col", lithogui::LayoutDir::Column);
  spawnCol->fixedW = 200.0f;
  label(*spawnCol, "wp-spawns-title", "Spawns", lithogui::TextAlign::Center)->fixedH = 24.0f;
  spawns_ = addTo<lithogui::ListBox>(*spawnCol, "world-spawns");
  spawns_->flex = 1.0f;

  // Bottom row: World: <name> ... [Cancel] [Open].
  lithogui::Panel* bottom = box(*body, "wp-bottom", lithogui::LayoutDir::Row);
  bottom->fixedH = 32.0f;
  bottom->margin.t = 8.0f;
  label(*bottom, "wp-name-label", "World:")->fixedW = 70.0f;
  name_ = label(*bottom, "wp-name", "");
  name_->flex = 1.0f;
  lithogui::Button* cancel = addTo<lithogui::Button>(*bottom, "world-picker-back", "Cancel");
  cancel->fixedW = 110.0f;
  cancel->margin.l = 8.0f;
  cancel->onClick = [this](lithogui::Button&) { close(); };
  lithogui::Button* openBtn = addTo<lithogui::Button>(*bottom, "world-picker-open", "Open");
  openBtn->fixedW = 110.0f;
  openBtn->margin.l = 8.0f;
  openBtn->onClick = [this](lithogui::Button&) { activate(); };

  // Any close path (Cancel, Open, Escape through the context) drops every pointer: the cUiRoot
  // owns the popup and destroys it at its next safe point (pushModal's prune).
  popup->onClose = [this](lithogui::Popup&) {
    popup_ = nullptr; frame_ = nullptr; window_ = nullptr; list_ = nullptr; places_ = nullptr; spawns_ = nullptr;
    filter_ = nullptr; path_ = nullptr; status_ = nullptr; count_ = nullptr; name_ = nullptr;
  };
  popup_ = popup.get();
  frame_ = frame;
  window_ = win;
  placedW_ = placedH_ = placedK_ = 0.f;
  place(root, k);  // design size before the context's open-time layout
  root.pushModal(std::move(popup));
  place(root, k);
}

void cWorldPicker::place(ui::cUiRoot& root, float k) {
  if (!popup_ || !frame_) return;
  const lithogui::Rect vp = root.root().rect();
  const float w = vp.w > 0.f ? vp.w : 1280.f, h = vp.h > 0.f ? vp.h : 720.f;
  frame_->setDesignSize(w / k, h / k);
  popup_->layout({vp.x, vp.y, w, h}, root.gui().style());
  placedW_ = w; placedH_ = h; placedK_ = k;
  root.touchPaint();
}

void cWorldPicker::tick(ui::cUiRoot& root, float k) {
  if (!popup_) return;
  k = std::max(1.f, k);
  const lithogui::Rect vp = root.root().rect();
  if (vp.w != placedW_ || vp.h != placedH_ || k != placedK_) place(root, k);
  if (filter_ && filter_->text() != filterText_) {
    filterText_ = filter_->text();
    refilter();
  }
}

void cWorldPicker::close() {
  if (popup_) popup_->close();  // onClose clears the pointers
}

void cWorldPicker::rescan() {
  rows_ = cWorldCatalog::instance().listWorlds(savesRoot_);
  size_t saved = 0;
  for (const auto& r : rows_)
    if (r.catalog < 0) ++saved;
  if (status_) {
    std::error_code ec;
    const bool haveRoot = !savesRoot_.empty() && std::filesystem::is_directory(savesRoot_, ec);
    status_->setText(haveRoot ? "Ready" : "No saves folder");
  }
  if (path_ && !savesRoot_.empty())
    path_->setText(savesRoot_ + "  (" + std::to_string(saved) + (saved == 1 ? " saved world)" : " saved worlds)"));
  refilter();
}

void cWorldPicker::refilter() {
  const std::string keep = selected_ >= 0 && size_t(selected_) < visible_.size() ? rows_[visible_[size_t(selected_)]].id : "";
  const std::string needle = lower(filterText_);
  visible_.clear();
  for (size_t i = 0; i < rows_.size(); ++i) {
    const auto& r = rows_[i];
    if (place_ == 1 && r.catalog < 0) continue;
    if (place_ == 2 && r.folder.empty()) continue;
    if (!needle.empty() && lower(r.title + " " + r.id + " " + r.kind).find(needle) == std::string::npos) continue;
    visible_.push_back(i);
  }
  if (count_) count_->setText(std::to_string(visible_.size()) + (visible_.size() == 1 ? " world" : " worlds"));
  int sel = visible_.empty() ? -1 : 0;
  for (size_t i = 0; i < visible_.size(); ++i)
    if (rows_[visible_[i]].id == keep) sel = int(i);
  if (list_) list_->setScrollY(0.f);
  select(sel);
}

bool cWorldPicker::isCurrent(const cWorldCatalog::Listing& l) const {
  if (!currentFolder_.empty()) return !l.folder.empty() && normPath(l.folder) == currentFolder_;
  return l.catalog >= 0 && l.catalog == current_;
}

std::string cWorldPicker::rowText(int i) const {
  const cWorldCatalog::Listing* l = visibleRow(i);
  if (!l) return "";
  const std::string title = l->title + (isCurrent(*l) ? "  (loaded)" : "");
  return padTo(title, kNameCol) + padTo(l->kind, kKindCol) + (l->modified.empty() ? std::string("--") : l->modified);
}

void cWorldPicker::select(int i) {
  selected_ = (i >= 0 && size_t(i) < visible_.size()) ? i : -1;
  if (list_) list_->setSelectedIndex(selected_);
  spawnKeys_.clear();
  std::vector<std::string> texts;
  const cWorldCatalog::Listing* l = visibleRow(selected_);
  if (l) {
    std::vector<std::string> keys;
    if (isCurrent(*l)) {
      keys.push_back("");
      for (const std::string& s : currentSpawns_) keys.push_back(s);
    } else if (l->catalog >= 0) {
      keys = l->spawns;
    } else {
      keys.push_back("spawn");
      std::string err;
      for (const auto& m : cWorldSave::readTpMarks(l->folder, &err))
        if (!m.name.empty() && std::find(keys.begin(), keys.end(), m.name) == keys.end()) keys.push_back(m.name);
    }
    for (const std::string& key : keys) {
      spawnKeys_.push_back(key);
      texts.push_back(key.empty() ? std::string("Continue here") : key == "spawn" ? std::string("World spawn") : key);
    }
  }
  if (spawns_) {
    spawns_->items() = texts;
    spawns_->setSelectedIndex(texts.empty() ? -1 : 0);
    spawns_->setScrollY(0.f);
  }
  if (name_) name_->setText(l ? l->title + (l->folder.empty() ? std::string() : "   " + l->folder) : std::string());
  if (ui_) ui_->touchPaint();
}

void cWorldPicker::activate() {
  const cWorldCatalog::Listing* l = visibleRow(selected_);
  if (!l) return;
  const int si = spawns_ ? spawns_->selectedIndex() : 0;
  const std::string key = si >= 0 && size_t(si) < spawnKeys_.size() ? spawnKeys_[size_t(si)] : std::string("spawn");
  // Copy everything the callbacks need before close(): the row lives in rows_ (kept), but the
  // callbacks may re-open the picker or load a world.
  const int catalog = l->catalog;
  const std::string folder = l->folder;
  const bool viaFolder = catalog < 0 || (isCurrent(*l) && !currentFolder_.empty());
  const PickFn pick = onPick_;
  const PickFolderFn pickFolder = onPickFolder_;
  close();
  if (viaFolder) {
    if (pickFolder && !folder.empty()) pickFolder(folder, key);
  } else if (pick) {
    pick(catalog, key);
  }
}

}  // namespace lithokraft
