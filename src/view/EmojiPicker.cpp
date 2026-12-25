#include "view/EmojiPicker.h"
#include "view/ElementEmojiGrid.h"
#include "view/ViewSystem.h"

#include "common/runtime/AppRuntime.h"
#include "view/types/Names.h"
#include "view/ShellTypes.h"
#include "view/ViewCatalog.h"
#include "view/shell/DataModelHost.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/widgets/ElementFormControlTextArea.h>
#include <ui/base/StringUtilities.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace pp::dude::view {
namespace {

/** Prefetch / keep this many sections ahead of and behind the active category. */
constexpr int kWindowSectionSpan = 4;

/** A category is the active one once its first column is this close to the view's left edge (dp). */
constexpr float kKeyboardActiveSlackDp = 8.f;
constexpr const char* kKeyboardBodyId = "emoji-keyboard-body";
constexpr const char* kKeyboardGridId = "emoji-keyboard-grid";
constexpr const char* kKeyPopupId = "emoji-key-popup";
/** The press preview: this much wider than the emoji's place and rising this far above it (dp), up at least this long
    on a quick tap. */
constexpr float kKeyPopupWiderDp = 16.f;
constexpr float kKeyPopupRiseDp = 24.f;
constexpr float kKeyPopupEdgeDp = 2.f;
constexpr auto kKeyPopupMinimum = std::chrono::milliseconds(100);

ui::String Px(const float px) {
  return (std::to_string(static_cast<int>(std::lround(px))) + "px").c_str();
}

} // namespace

EmojiPicker* EmojiPicker::installed_instance_ = nullptr;

EmojiPicker::EmojiPicker() = default;

void EmojiPicker::InstallInstance(EmojiPicker& controller) {
  installed_instance_ = &controller;
}

void EmojiPicker::ClearInstance() {
  installed_instance_ = nullptr;
}

EmojiPicker& EmojiPicker::Instance() {
  if (!installed_instance_) {
    throw std::runtime_error("EmojiPicker not installed");
  }
  return *installed_instance_;
}

void EmojiPicker::BindShellNavigation(ShellNavigationPorts ports) {
  shell_navigation_ = std::move(ports);
}

void EmojiPicker::BindShellFeedback(ShellFeedbackPorts ports) {
  shell_feedback_ = std::move(ports);
}

void EmojiPicker::BindFlowCoordinator(FlowCoordinatorPorts ports) {
  flow_coordinator_ = std::move(ports);
}

void EmojiPicker::BindRecents(EmojiRecentsPorts ports) {
  recents_ = std::move(ports);
}

std::vector<std::string> EmojiPicker::LoadRecent() const {
  return recents_.load ? recents_.load() : std::vector<std::string>{};
}

bool EmojiPicker::RegisterModel(ui::Context* context) {
  if (!context) {
    return false;
  }
  context_ = context;

  return DataModelHost::Instance().Register(context, "emoji_picker", [this](ui::DataModelConstructor& ctor) {
    auto& controller = *this;
    if (auto cell = ctor.RegisterStruct<Cell>()) {
      cell.RegisterMember("glyph", &Cell::glyph);
    }
    // Register array element types before struct members that hold those arrays.
    ctor.RegisterArray<std::vector<Cell>>();
    if (auto section = ctor.RegisterStruct<Section>()) {
      section.RegisterMember("id", &Section::id);
      section.RegisterMember("element_id", &Section::element_id);
      section.RegisterMember("label", &Section::label);
      section.RegisterMember("cells", &Section::cells);
    }
    ctor.RegisterArray<std::vector<Section>>();
    if (auto tab = ctor.RegisterStruct<RailTab>()) {
      tab.RegisterMember("id", &RailTab::id);
      tab.RegisterMember("icon", &RailTab::icon);
      tab.RegisterMember("active", &RailTab::active);
    }
    ctor.RegisterArray<std::vector<RailTab>>();
    ctor.Bind("title", &controller.title_);
    ctor.Bind("active_category", &controller.active_category_);
    ctor.Bind("active_label", &controller.active_label_);
    ctor.Bind("rail_tabs", &controller.rail_tabs_);
    ctor.Bind("sections", &controller.sections_);
    ctor.Bind("keyboard_width", &controller.keyboard_width_);
    ctor.BindFunc("reacting", [&controller](ui::Variant& out) { out = controller.mode_ == Mode::React; });
    ctor.Bind("key_popup_shown", &controller.key_popup_.shown);
    ctor.Bind("key_popup_glyph", &controller.key_popup_.glyph);
    ctor.Bind("key_popup_left", &controller.key_popup_.left);
    ctor.Bind("key_popup_top", &controller.key_popup_.top);
    ctor.Bind("key_popup_width", &controller.key_popup_.width);
    ctor.Bind("key_popup_height", &controller.key_popup_.height);
    ctor.BindEventCallback("select_emoji", &EmojiPicker::SelectEmojiCallback);
    ctor.BindEventCallback("pick_emoji", &EmojiPicker::PickEmojiCallback);
    ctor.BindEventCallback("press_emoji", &EmojiPicker::PressEmojiCallback);
    ctor.BindEventCallback("release_emoji", &EmojiPicker::ReleaseEmojiCallback);
    ctor.BindEventCallback("select_category", &EmojiPicker::SelectCategoryCallback);
    ctor.BindEventCallback("on_scroll", &EmojiPicker::OnScrollCallback);
    ctor.BindEventCallback("cancel_picker", &EmojiPicker::CancelCallback);
    ctor.BindEventCallback("erase_last", &EmojiPicker::EraseLastCallback);
  });
}

void EmojiPicker::OpenInsert(InsertTarget target) {
  // The emoji key again (a keyboard key while the emoji keyboard is up): back to the keyboard.
  if (IsBottomChromeEmojiOpen() && mode_ == Mode::Insert) {
    CloseToKeyboard();
    return;
  }
  // Else the emoji key while a reaction's keyboard is up: the field's instead.
  if (layer_id_ >= 0 || bottom_chrome_mode_) {
    Close();
  }
  mode_ = Mode::Insert;
  react_message_id_.clear();
  insert_target_ = std::move(target);
  on_react_pick_ = nullptr;
  title_ = ViewText("chat.emoji_sheet").c_str();
  active_category_.clear();

  // The emoji keyboard where the shell has one (its grid), else the panel (its list): built for the one shown.
  if (shell_navigation_.uses_bottom_chrome && shell_navigation_.uses_bottom_chrome()) {
    OpenBottomChromePresentation();
  }
  RebuildModel();
  DirtyAll();
  if (!bottom_chrome_mode_) {
    OpenOverlayPresentation();
  }
}

void EmojiPicker::OpenReact(std::string message_id, std::function<void(std::string emoji)> on_pick) {
  if (IsBottomChromeEmojiOpen()) {
    Close();
  }
  if (layer_id_ >= 0) {
    Close();
  }
  mode_ = Mode::React;
  react_message_id_ = std::move(message_id);
  on_react_pick_ = std::move(on_pick);
  insert_target_ = {};
  title_ = ViewText("chat.react").c_str();
  active_category_.clear();
  // Phones: the emoji keyboard, as for a field (Hongwei 2026-12-24: the old sheet's side rail and list were another
  // layout); the desktop: its panel.
  if (shell_navigation_.uses_bottom_chrome && shell_navigation_.uses_bottom_chrome()) {
    OpenBottomChromePresentation();
  }
  RebuildModel();
  DirtyAll();
  if (!bottom_chrome_mode_) {
    OpenOverlayPresentation();
  }
}

bool EmojiPicker::IsBottomChromeEmojiOpen() const {
  if (bottom_chrome_mode_) {
    return true;
  }
  return shell_navigation_.bottom_chrome_open && shell_navigation_.bottom_chrome_open();
}

void EmojiPicker::OpenBottomChromePresentation() {
  if (!shell_navigation_.set_bottom_chrome) {
    bottom_chrome_mode_ = false;
    return;
  }
  // The emoji keyboard: in the on-screen keyboard's place and at its height, so the field above it stays put when one
  // takes over from the other (Hongwei 2026-12-17).
  BottomChromeSpec spec;
  spec.key = "emoji_picker";
  if (mode_ == Mode::React) {
    // Another key, the same markup: the composer's emoji key keeps its emoji (it opens the field's keyboard), as it
    // shows a keyboard only for the field's (.shell-body--emoji-keyboard).
    spec.key = "emoji_react";
    spec.rml_path = ViewCatalog::ResolvePath("emoji_picker");
  }
  bottom_chrome_mode_ = shell_navigation_.set_bottom_chrome(spec);
  if (bottom_chrome_mode_ && context_ && context_->GetNumDocuments() > 0) {
    panel_taps_.Attach(context_->GetDocument(0));
  }
}

void EmojiPicker::OpenOverlayPresentation() {
  bottom_chrome_mode_ = false;
  PaneSpec spec;
  spec.key = "emoji_picker";
  // Phones: a page sheet opening at about a third of the screen (Kenneth 2026-11-05 原话 81); the desktop keeps its
  // centred panel.
  spec.page_sheet = true;
  spec.sheet_detent = SheetDetent::Small;
  if (mode_ == Mode::Insert) {
    spec.return_focus_id = "draft-input";
  }
  layer_id_ = shell_navigation_.push_layer ? shell_navigation_.push_layer(spec) : -1;
  RegisterFlow();
}

void EmojiPicker::RegisterFlow() {
  if (!flow_coordinator_.begin_modal) {
    return;
  }
  flow_coordinator_.begin_modal(layer_id_, []() { return false; }, [this]() { OnFlowDismissed(); });
}

void EmojiPicker::OnFlowDismissed() {
  layer_id_ = -1;
  ResetState();
  DirtyAll();
}

void EmojiPicker::Close() {
  const bool was_bottom = bottom_chrome_mode_;
  const int closing_id = layer_id_;
  layer_id_ = -1;
  panel_taps_.Detach();
  ResetState();
  if (was_bottom && shell_navigation_.clear_bottom_chrome) {
    shell_navigation_.clear_bottom_chrome();
  }
  // The emoji keyboard began no modal flow (it is no layer).
  if (!was_bottom && flow_coordinator_.end_modal) {
    flow_coordinator_.end_modal();
  }
  if (closing_id >= 0 && shell_navigation_.close_layer) {
    shell_navigation_.close_layer(closing_id);
  }
  DirtyAll();
}

void EmojiPicker::FlushRecents() {
  if (recents_.flush) {
    recents_.flush();
  }
}

void EmojiPicker::ResetState() {
  FlushRecents();
  if (auto* grid = ui_dynamic_cast<ElementEmojiGrid*>(FindById(kKeyboardGridId))) {
    grid->SetGrid(nullptr); // its shapes go now, not with the document
  }
  keyboard_grid_.reset();
  keyboard_width_ = "0dp";
  keyboard_jump_.reset();
  key_popup_ = {};
  key_popup_until_.reset();
  categories_.clear();
  insert_target_ = {};
  on_react_pick_ = nullptr;
  bottom_chrome_mode_ = false;
  react_message_id_.clear();
  rail_tabs_.clear();
  sections_.clear();
  active_category_.clear();
  active_label_.clear();
  jump_to_.reset();
  window_begin_ = 0;
  window_end_ = 0;
  pending_scroll_extent_before_.reset();
  pending_scroll_offset_before_.reset();
}

void EmojiPicker::ComputeSectionWindow(int center_index, int section_count, int span, int prev_end, int& begin_out,
                                       int& end_out) {
  if (section_count <= 0 || span <= 0) {
    begin_out = 0;
    end_out = 0;
    return;
  }
  const int use_span = std::min(span, section_count);
  // Grow end ahead of center and never shrink — empty sections below have no height, so
  // scroll-driven load requires the window to expand as the user moves down.
  const int desired_end = std::min(section_count, std::max(use_span, center_index + use_span));
  end_out = std::max(prev_end, desired_end);
  // Unload only well above the active category (behind the viewport).
  begin_out = std::max(0, center_index - use_span);
  if (begin_out > end_out) {
    begin_out = std::max(0, end_out - use_span);
  }
}

void EmojiPicker::EnsureWindowAround(int center_index) {
  if (categories_.empty() || sections_.size() != categories_.size()) {
    return; // the emoji keyboard: its grid draws them all
  }
  const int n = static_cast<int>(categories_.size());
  const int prev_begin = window_begin_;
  ComputeSectionWindow(center_index, n, kWindowSectionSpan, window_end_, window_begin_, window_end_);

  ui::Element* body = FindScrollBody();
  // Sections loaded or unloaded above the viewport move what is in it: keep it in place (ApplyPendingScrollAdjust).
  if (window_begin_ != prev_begin && body) {
    pending_scroll_extent_before_ = body->GetScrollHeight();
    pending_scroll_offset_before_ = body->GetScrollTop();
  }

  for (int i = 0; i < n; ++i) {
    Section& section = sections_[static_cast<size_t>(i)];
    if (i >= window_begin_ && i < window_end_) {
      if (section.cells.empty()) {
        for (const std::string& glyph : categories_[static_cast<size_t>(i)].glyphs) {
          section.cells.push_back(Cell{glyph.c_str()});
        }
      }
    } else if (!section.cells.empty()) {
      section.cells = {};
    }
  }
}

void EmojiPicker::AfterLayout() {
  if (keyboard_grid_) {
    if (auto* grid = ui_dynamic_cast<ElementEmojiGrid*>(FindById(kKeyboardGridId))) {
      grid->SetGrid(keyboard_grid_);
    }
  }
  if (key_popup_until_) {
    const auto now = std::chrono::steady_clock::now();
    if (now >= *key_popup_until_) {
      HideKeyPopup(true);
    } else if (context_) {
      context_->RequestNextUpdate(std::chrono::duration<double>(*key_popup_until_ - now).count());
    }
  }
  if (const std::optional<std::string> jump = std::exchange(jump_to_, std::nullopt)) {
    if (ui::Element* el = FindSectionElement(*jump)) {
      el->ScrollIntoView(ui::ScrollIntoViewOptions(ui::ScrollAlignment::Start, ui::ScrollAlignment::Start));
      if (context_) {
        context_->RequestNextUpdate(0.0);
      }
    }
    return;
  }
  if (pending_scroll_extent_before_.has_value()) {
    ApplyPendingScrollAdjust();
    if (context_) {
      context_->RequestNextUpdate(0.0);
    }
  }
}

void EmojiPicker::ApplyPendingScrollAdjust() {
  if (!pending_scroll_extent_before_.has_value() || !pending_scroll_offset_before_.has_value()) {
    return;
  }
  ui::Element* body = FindScrollBody();
  if (!body) {
    pending_scroll_extent_before_.reset();
    pending_scroll_offset_before_.reset();
    return;
  }
  const float delta = *pending_scroll_extent_before_ - body->GetScrollHeight();
  body->SetScrollTop(std::max(0.f, *pending_scroll_offset_before_ - delta));
  pending_scroll_extent_before_.reset();
  pending_scroll_offset_before_.reset();
}

void EmojiPicker::RebuildModel() {
  categories_ = EmojiCatalog::BuildWithRecent(LoadRecent());

  rail_tabs_.clear();
  sections_.clear();
  keyboard_grid_.reset();
  keyboard_width_ = "0dp";
  keyboard_jump_.reset();
  window_begin_ = 0;
  window_end_ = 0;
  pending_scroll_extent_before_.reset();
  pending_scroll_offset_before_.reset();
  rail_tabs_.reserve(categories_.size());

  for (const EmojiCategory& cat : categories_) {
    RailTab tab;
    tab.id = cat.id.c_str();
    tab.icon = ("../icons/v2/" + cat.rail_icon + ".svg").c_str();
    rail_tabs_.push_back(std::move(tab));
  }
  if (bottom_chrome_mode_) {
    keyboard_grid_ = std::make_shared<const EmojiKeyboardGrid>(categories_);
    keyboard_width_ = (std::to_string(static_cast<int>(keyboard_grid_->ColumnCount()) *
                                      static_cast<int>(EmojiKeyboardGrid::kColumnDp)) +
                       "dp")
                          .c_str();
  } else {
    sections_.reserve(categories_.size());
    for (const EmojiCategory& cat : categories_) {
      Section section;
      section.id = cat.id.c_str();
      section.element_id = ("emoji-section-" + cat.id).c_str();
      section.label = ViewText("emoji.category." + cat.id).c_str();
      sections_.push_back(std::move(section));
    }
  }

  if (active_category_.empty() && !categories_.empty()) {
    active_category_ = categories_.front().id.c_str();
  }
  int active_index = 0;
  for (int i = 0; i < static_cast<int>(categories_.size()); ++i) {
    if (categories_[static_cast<size_t>(i)].id == active_category_.c_str()) {
      active_index = i;
      break;
    }
  }
  SetActive(active_index);
  EnsureWindowAround(active_index);
}

bool EmojiPicker::SetActive(const int active_index) {
  bool changed = false;
  if (active_index >= 0 && active_index < static_cast<int>(categories_.size())) {
    const ui::String id = categories_[static_cast<size_t>(active_index)].id.c_str();
    changed = id != active_category_;
    active_category_ = id;
  }
  for (int i = 0; i < static_cast<int>(rail_tabs_.size()); ++i) {
    RailTab& tab = rail_tabs_[static_cast<size_t>(i)];
    changed = changed || tab.active != (i == active_index);
    tab.active = (i == active_index);
  }
  return SetActiveLabel(active_index) || changed;
}

bool EmojiPicker::SetActiveLabel(const int active_index) {
  const ui::String label = active_index >= 0 && active_index < static_cast<int>(categories_.size())
                               ? ViewText("emoji.category." + categories_[static_cast<size_t>(active_index)].id).c_str()
                               : "";
  if (label == active_label_) {
    return false;
  }
  active_label_ = label;
  return true;
}

void EmojiPicker::DirtyAll() {
  DataModelHost::Instance().Dirty("emoji_picker", "title");
  DataModelHost::Instance().Dirty("emoji_picker", "active_category");
  DataModelHost::Instance().Dirty("emoji_picker", "active_label");
  DataModelHost::Instance().Dirty("emoji_picker", "rail_tabs");
  DataModelHost::Instance().Dirty("emoji_picker", "sections");
  DataModelHost::Instance().Dirty("emoji_picker", "keyboard_width");
  DataModelHost::Instance().Dirty("emoji_picker", "reacting");
  DataModelHost::Instance().Dirty("emoji_picker", "key_popup_shown");
}

void EmojiPicker::OnEmojiPicked(const std::string& glyph) {
  const std::string key = recents_.remember ? recents_.remember(glyph) : glyph;
  if (key.empty()) {
    return;
  }
  if (mode_ == Mode::Insert) {
    // The phone's emoji keyboard stays up for the next one (the on-screen keyboard stays down). The desktop's panel
    // closes and gives the field its focus back.
    if (bottom_chrome_mode_) {
      if (insert_target_.insert) {
        insert_target_.insert(key, /*restore_focus=*/false);
      }
      return;
    }
    auto insert = std::move(insert_target_.insert);
    Close();
    if (insert) {
      insert(key, /*restore_focus=*/true);
    }
    return;
  }
  auto pick = std::move(on_react_pick_);
  Close();
  if (pick) {
    pick(key);
  }
}

void EmojiPicker::EraseLast() {
  if (bottom_chrome_mode_ && insert_target_.erase_last) {
    insert_target_.erase_last();
  }
}

ui::Element* EmojiPicker::FindById(const std::string& id) const {
  if (!context_ || id.empty()) {
    return nullptr;
  }
  for (int i = 0; i < context_->GetNumDocuments(); ++i) {
    if (ui::ElementDocument* d = context_->GetDocument(i)) {
      if (ui::Element* el = d->GetElementById(id.c_str())) {
        return el;
      }
    }
  }
  return nullptr;
}

ui::Element* EmojiPicker::FindScrollBody() const {
  return FindById(bottom_chrome_mode_ ? kKeyboardBodyId : "emoji-picker-body");
}

ui::Element* EmojiPicker::FindSectionElement(const std::string& category_id) const {
  return FindById("emoji-section-" + category_id);
}

int EmojiPicker::KeyboardActiveIndex(ui::Element& body) {
  const float offset = body.GetScrollLeft();
  if (keyboard_jump_ && std::abs(offset - keyboard_jump_->second) < 1.f) {
    return keyboard_jump_->first;
  }
  keyboard_jump_.reset();
  const float ratio = context_ ? context_->GetDensityIndependentPixelRatio() : 1.f;
  const float column = std::floor((offset + kKeyboardActiveSlackDp * ratio) / (EmojiKeyboardGrid::kColumnDp * ratio));
  return static_cast<int>(keyboard_grid_->CategoryOf(static_cast<size_t>(std::max(0.f, column))));
}

void EmojiPicker::UpdateActiveFromScroll() {
  ui::Element* body = FindScrollBody();
  if (!body || categories_.empty() || jump_to_) {
    return;
  }
  if (keyboard_grid_) {
    HideKeyPopup(true); // a drag, not a tap
    // Counted in columns from the scroll offset: nothing on the page is measured.
    if (SetActive(KeyboardActiveIndex(*body))) {
      DirtyAll();
    }
    return;
  }

  // The list: the category whose top has passed the body's.
  const float probe = body->GetAbsoluteTop() + 8.f;
  int active_index = 0;
  for (int i = 0; i < static_cast<int>(sections_.size()); ++i) {
    const Section& section = sections_[static_cast<size_t>(i)];
    ui::Element* el = FindSectionElement(section.id.c_str());
    if (!el || section.cells.empty()) {
      continue; // not loaded: no size, its start says nothing
    }
    if (el->GetAbsoluteTop() <= probe) {
      active_index = i;
    }
  }

  const bool changed = SetActive(active_index);
  const int prev_begin = window_begin_;
  const int prev_end = window_end_;
  EnsureWindowAround(active_index);
  if (window_begin_ != prev_begin || window_end_ != prev_end) {
    DataModelHost::Instance().Dirty("emoji_picker", "sections");
  }
  if (changed) {
    DataModelHost::Instance().Dirty("emoji_picker", "rail_tabs");
    DataModelHost::Instance().Dirty("emoji_picker", "active_category");
    DataModelHost::Instance().Dirty("emoji_picker", "active_label");
  }
}

void EmojiPicker::ScrollToCategory(const std::string& category_id) {
  int target = -1;
  for (int i = 0; i < static_cast<int>(categories_.size()); ++i) {
    if (categories_[static_cast<size_t>(i)].id == category_id) {
      target = i;
      break;
    }
  }
  if (target < 0) {
    return;
  }
  if (keyboard_grid_) {
    // The category's first column to the left edge, at once: its place is a column count.
    if (ui::Element* body = FindScrollBody()) {
      const float ratio = context_ ? context_->GetDensityIndependentPixelRatio() : 1.f;
      body->SetScrollLeft(static_cast<float>(keyboard_grid_->FirstColumn(static_cast<size_t>(target))) *
                          EmojiKeyboardGrid::kColumnDp * ratio);
      keyboard_jump_ = std::make_pair(target, body->GetScrollLeft());
    }
    SetActive(target);
    DirtyAll();
    return;
  }
  SetActive(target);
  EnsureWindowAround(target);
  DirtyAll();
  // The category's top to the body's, once the sections just loaded have their places; that replaces keeping the old
  // view in place.
  pending_scroll_extent_before_.reset();
  pending_scroll_offset_before_.reset();
  jump_to_ = category_id;
}

void EmojiPicker::PickAt(ui::Event& event) {
  auto* grid = ui_dynamic_cast<ElementEmojiGrid*>(event.GetCurrentElement());
  if (!grid) {
    return;
  }
  const ui::Vector2f point(event.GetParameter<float>("mouse_x", -1.f), event.GetParameter<float>("mouse_y", -1.f));
  if (const std::string* glyph = grid->GlyphAt(point)) {
    OnEmojiPicked(std::string(*glyph)); // a copy: a pick that closes the picker drops the grid
  }
}

void EmojiPicker::SelectEmojiCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args) {
  if (args.empty()) {
    return;
  }
  Instance().OnEmojiPicked(args[0].Get<ui::String>().c_str());
}

void EmojiPicker::SelectCategoryCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args) {
  if (args.empty()) {
    return;
  }
  Instance().ScrollToCategory(args[0].Get<ui::String>().c_str());
}

void EmojiPicker::ShowKeyPopup(ui::Event& event) {
  auto* grid = ui_dynamic_cast<ElementEmojiGrid*>(event.GetCurrentElement());
  ui::Element* popup = FindById(kKeyPopupId);
  ui::Element* frame = popup ? popup->GetParentNode() : nullptr;
  if (!grid || !frame || !context_) {
    return;
  }
  const ui::Vector2f point(event.GetParameter<float>("mouse_x", -1.f), event.GetParameter<float>("mouse_y", -1.f));
  const std::optional<ElementEmojiGrid::Place> place = grid->PlaceAt(point);
  if (!place) {
    return;
  }
  const float ratio = context_->GetDensityIndependentPixelRatio();
  const ui::Vector2f cell = grid->PlaceSize();
  const ui::Vector2f size(cell.x + kKeyPopupWiderDp * ratio, cell.y + kKeyPopupRiseDp * ratio);
  // Over the place, its bottom on the place's, kept inside the panel's sides.
  const ui::Vector2f at = grid->PlaceOrigin(*place) - frame->GetAbsoluteOffset(ui::BoxArea::Padding);
  const float frame_width = frame->GetBox().GetSize(ui::BoxArea::Padding).x;
  const float left = std::clamp(at.x + (cell.x - size.x) * .5f, kKeyPopupEdgeDp * ratio,
                                std::max(kKeyPopupEdgeDp * ratio, frame_width - size.x - kKeyPopupEdgeDp * ratio));
  key_popup_.shown = true;
  key_popup_.glyph = grid->Grid()->At(place->column, place->row)->c_str();
  key_popup_.left = Px(left);
  key_popup_.top = Px(at.y + cell.y - size.y);
  key_popup_.width = Px(size.x);
  key_popup_.height = Px(size.y);
  key_popup_since_ = std::chrono::steady_clock::now();
  key_popup_until_.reset();
  for (const char* name : {"key_popup_shown", "key_popup_glyph", "key_popup_left", "key_popup_top", "key_popup_width",
                           "key_popup_height"}) {
    DataModelHost::Instance().Dirty("emoji_picker", name);
  }
}

void EmojiPicker::HideKeyPopup(const bool now) {
  if (!key_popup_.shown) {
    return;
  }
  const auto until = key_popup_since_ + kKeyPopupMinimum;
  if (!now && std::chrono::steady_clock::now() < until) {
    key_popup_until_ = until; // a quick tap: AfterLayout takes it down
    if (context_) {
      context_->RequestNextUpdate(0.0);
    }
    return;
  }
  key_popup_.shown = false;
  key_popup_until_.reset();
  DataModelHost::Instance().Dirty("emoji_picker", "key_popup_shown");
  if (context_) {
    context_->RequestNextUpdate(0.0);
  }
}

void EmojiPicker::PressEmojiCallback(ui::DataModelHandle, ui::Event& event, const ui::VariantList&) {
  Instance().ShowKeyPopup(event);
}

void EmojiPicker::ReleaseEmojiCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
  // Also a mouseout as the document goes, maybe after the picker has gone.
  if (installed_instance_) {
    installed_instance_->HideKeyPopup(false);
  }
}

void EmojiPicker::PickEmojiCallback(ui::DataModelHandle, ui::Event& event, const ui::VariantList&) {
  Instance().PickAt(event);
}

void EmojiPicker::OnScrollCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
  Instance().UpdateActiveFromScroll();
}

void EmojiPicker::CancelCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
  Instance().Close();
}

void EmojiPicker::EraseLastCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&) {
  Instance().EraseLast();
}

void EmojiPicker::CloseToKeyboard() {
  const std::string field_id = insert_target_.field_id;
  Close();
  // The field takes the focus with the caret after the last emoji; the keyboard comes up with it.
  auto* field = ui_dynamic_cast<ui::ElementFormControlTextArea*>(FindById(field_id));
  if (!field) {
    return;
  }
  const ui::String value = field->GetValue();
  const int end = ui::StringUtilities::ConvertByteOffsetToCharacterOffset(value, static_cast<int>(value.size()));
  field->Focus();
  field->SetSelectionRange(end, end);
}

void EmojiPicker::PanelTaps::Attach(ui::Element* document) {
  Detach();
  if (!document) {
    return;
  }
  document_ = document->GetObserverPtr();
  document->AddEventListener(ui::EventId::Mousedown, this);
}

void EmojiPicker::PanelTaps::Detach() {
  if (ui::Element* document = document_.get()) {
    document->RemoveEventListener(ui::EventId::Mousedown, this);
  }
  document_ = nullptr;
}

void EmojiPicker::PanelTaps::ProcessEvent(ui::Event& event) {
  if (owner_.mode_ == Mode::React) {
    // A reaction's keyboard: a press anywhere else closes it and goes on (in the field, the keyboard comes up; the
    // emoji key, which switches to the field's emoji keyboard first, is left to that).
    for (ui::Element* e = event.GetTargetElement(); e; e = e->GetParentNode()) {
      if (e->GetId() == "shell-emoji-keyboard-panel") {
        return;
      }
    }
    AppRuntime::PostUI([&owner = owner_]() {
      if (owner.mode_ == Mode::React && owner.IsOpen()) {
        owner.Close();
      }
    });
    return;
  }
  const std::string& field_id = owner_.insert_target_.field_id;
  for (ui::Element* e = event.GetTargetElement(); e; e = e->GetParentNode()) {
    // The field: the keyboard instead (the press is not let through: CloseToKeyboard focuses it, caret at its end).
    if (!field_id.empty() && e->GetId() == field_id.c_str()) {
      event.StopPropagation();
      AppRuntime::PostUI([&owner = owner_]() { owner.CloseToKeyboard(); });
      return;
    }
    if (e->GetId() == "chat-messages") {
      AppRuntime::PostUI([&owner = owner_]() { owner.Close(); });
      return;
    }
  }
}

} // namespace pp::dude::view
