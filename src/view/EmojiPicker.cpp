#include "view/EmojiPicker.h"
#include "view/ViewSystem.h"

#include "common/runtime/AppRuntime.h"
#include "view/types/Names.h"
#include "view/ShellTypes.h"
#include "view/shell/DataModelHost.h"

#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/widgets/ElementFormControlTextArea.h>
#include <ui/base/StringUtilities.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace pp::dude::view {
namespace {

/** Prefetch / keep this many sections ahead of and behind the active category. */
constexpr int kWindowSectionSpan = 4;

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
      tab.RegisterMember("glyph", &RailTab::glyph);
      tab.RegisterMember("active", &RailTab::active);
    }
    ctor.RegisterArray<std::vector<RailTab>>();
    ctor.Bind("title", &controller.title_);
    ctor.Bind("active_category", &controller.active_category_);
    ctor.Bind("rail_tabs", &controller.rail_tabs_);
    ctor.Bind("sections", &controller.sections_);
    ctor.BindEventCallback("select_emoji", &EmojiPicker::SelectEmojiCallback);
    ctor.BindEventCallback("select_category", &EmojiPicker::SelectCategoryCallback);
    ctor.BindEventCallback("on_scroll", &EmojiPicker::OnScrollCallback);
    ctor.BindEventCallback("cancel_picker", &EmojiPicker::CancelCallback);
    ctor.BindEventCallback("erase_last", &EmojiPicker::EraseLastCallback);
  });
}

void EmojiPicker::OpenInsert(InsertTarget target) {
  // The emoji key again (a keyboard key while the emoji keyboard is up): back to the keyboard.
  if (IsBottomChromeEmojiOpen()) {
    CloseToKeyboard();
    return;
  }
  if (layer_id_ >= 0) {
    Close();
  }
  mode_ = Mode::Insert;
  react_message_id_.clear();
  insert_target_ = std::move(target);
  on_react_pick_ = nullptr;
  title_ = ViewText("chat.emoji_sheet").c_str();
  active_category_.clear();
  RebuildModel();
  DirtyAll();

  const bool prefer_bottom = shell_navigation_.uses_bottom_chrome && shell_navigation_.uses_bottom_chrome();
  if (prefer_bottom) {
    OpenBottomChromePresentation();
    if (bottom_chrome_mode_) {
      return;
    }
  }
  OpenOverlayPresentation();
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
  RebuildModel();
  DirtyAll();
  OpenOverlayPresentation();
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

void EmojiPicker::ResetState() {
  insert_target_ = {};
  on_react_pick_ = nullptr;
  bottom_chrome_mode_ = false;
  react_message_id_.clear();
  rail_tabs_.clear();
  sections_.clear();
  active_category_.clear();
  window_begin_ = 0;
  window_end_ = 0;
  pending_scroll_height_before_.reset();
  pending_scroll_top_before_.reset();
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
  const std::vector<EmojiCategory> cats = EmojiCatalog::BuildWithRecent(LoadRecent());
  if (cats.empty() || sections_.size() != cats.size()) {
    return;
  }
  const int n = static_cast<int>(cats.size());
  const int prev_begin = window_begin_;
  ComputeSectionWindow(center_index, n, kWindowSectionSpan, window_end_, window_begin_, window_end_);

  ui::Element* body = FindScrollBody();
  const bool unloading_above = window_begin_ > prev_begin;
  if (unloading_above && body) {
    pending_scroll_height_before_ = body->GetScrollHeight();
    pending_scroll_top_before_ = body->GetScrollTop();
  }

  for (int i = 0; i < n; ++i) {
    Section& section = sections_[static_cast<size_t>(i)];
    if (i >= window_begin_ && i < window_end_) {
      if (section.cells.empty()) {
        section.cells.reserve(cats[static_cast<size_t>(i)].glyphs.size());
        for (const std::string& g : cats[static_cast<size_t>(i)].glyphs) {
          Cell cell;
          cell.glyph = g.c_str();
          section.cells.push_back(std::move(cell));
        }
      }
    } else if (!section.cells.empty()) {
      section.cells.clear();
      section.cells.shrink_to_fit();
    }
  }
}

void EmojiPicker::ApplyPendingScrollAdjust() {
  if (!pending_scroll_height_before_.has_value() || !pending_scroll_top_before_.has_value()) {
    return;
  }
  ui::Element* body = FindScrollBody();
  if (!body) {
    pending_scroll_height_before_.reset();
    pending_scroll_top_before_.reset();
    return;
  }
  const float delta = *pending_scroll_height_before_ - body->GetScrollHeight();
  body->SetScrollTop(std::max(0.f, *pending_scroll_top_before_ - delta));
  pending_scroll_height_before_.reset();
  pending_scroll_top_before_.reset();
}

void EmojiPicker::RebuildModel() {
  const std::vector<EmojiCategory> cats = EmojiCatalog::BuildWithRecent(LoadRecent());

  rail_tabs_.clear();
  sections_.clear();
  window_begin_ = 0;
  window_end_ = 0;
  pending_scroll_height_before_.reset();
  pending_scroll_top_before_.reset();
  rail_tabs_.reserve(cats.size());
  sections_.reserve(cats.size());

  for (const EmojiCategory& cat : cats) {
    RailTab tab;
    tab.id = cat.id.c_str();
    tab.glyph = cat.rail_glyph.c_str();
    tab.active = false;
    rail_tabs_.push_back(std::move(tab));

    Section section;
    section.id = cat.id.c_str();
    section.element_id = ("emoji-section-" + cat.id).c_str();
    section.label = ViewText("emoji.category." + cat.id).c_str();
    sections_.push_back(std::move(section));
  }

  if (active_category_.empty() && !cats.empty()) {
    active_category_ = cats.front().id.c_str();
  }

  int active_index = 0;
  for (int i = 0; i < static_cast<int>(cats.size()); ++i) {
    if (cats[static_cast<size_t>(i)].id == active_category_.c_str()) {
      active_index = i;
      break;
    }
  }
  for (int i = 0; i < static_cast<int>(rail_tabs_.size()); ++i) {
    rail_tabs_[static_cast<size_t>(i)].active = (i == active_index);
  }
  EnsureWindowAround(active_index);
}

void EmojiPicker::DirtyAll() {
  DataModelHost::Instance().Dirty("emoji_picker", "title");
  DataModelHost::Instance().Dirty("emoji_picker", "active_category");
  DataModelHost::Instance().Dirty("emoji_picker", "rail_tabs");
  DataModelHost::Instance().Dirty("emoji_picker", "sections");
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
  return FindById("emoji-picker-body");
}

ui::Element* EmojiPicker::FindSectionElement(const std::string& category_id) const {
  return FindById("emoji-section-" + category_id);
}

void EmojiPicker::UpdateActiveFromScroll() {
  ui::Element* body = FindScrollBody();
  if (!body || sections_.empty()) {
    return;
  }
  const float probe_y = body->GetAbsoluteTop() + 8.f;

  std::string best = sections_.front().id.c_str();
  for (const Section& section : sections_) {
    ui::Element* el = FindSectionElement(section.id.c_str());
    if (!el) {
      continue;
    }
    if (el->GetAbsoluteTop() <= probe_y) {
      best = section.id.c_str();
    }
  }

  int active_index = 0;
  for (int i = 0; i < static_cast<int>(sections_.size()); ++i) {
    if (sections_[static_cast<size_t>(i)].id.c_str() == best) {
      active_index = i;
      break;
    }
  }

  const bool category_changed = (best != active_category_.c_str());
  if (category_changed) {
    active_category_ = best.c_str();
  }
  for (int i = 0; i < static_cast<int>(rail_tabs_.size()); ++i) {
    rail_tabs_[static_cast<size_t>(i)].active = (i == active_index);
  }

  const int prev_begin = window_begin_;
  const int prev_end = window_end_;
  EnsureWindowAround(active_index);

  if (category_changed) {
    DataModelHost::Instance().Dirty("emoji_picker", "rail_tabs");
    DataModelHost::Instance().Dirty("emoji_picker", "active_category");
  }
  if (window_begin_ != prev_begin || window_end_ != prev_end) {
    DataModelHost::Instance().Dirty("emoji_picker", "sections");
    // Unloading above shrinks scroll height — restore after the next layout pass.
    if (pending_scroll_height_before_.has_value()) {
      AppRuntime::PostUI([]() { EmojiPicker::Instance().ApplyPendingScrollAdjust(); });
    }
  } else if (category_changed) {
    DataModelHost::Instance().Dirty("emoji_picker", "rail_tabs");
  }
}

void EmojiPicker::ScrollToCategory(const std::string& category_id) {
  int target = -1;
  for (int i = 0; i < static_cast<int>(sections_.size()); ++i) {
    if (sections_[static_cast<size_t>(i)].id.c_str() == category_id) {
      target = i;
      break;
    }
  }
  if (target < 0) {
    return;
  }
  active_category_ = category_id.c_str();
  for (int i = 0; i < static_cast<int>(rail_tabs_.size()); ++i) {
    rail_tabs_[static_cast<size_t>(i)].active = (i == target);
  }
  EnsureWindowAround(target);
  DirtyAll();
  if (pending_scroll_height_before_.has_value()) {
    AppRuntime::PostUI([]() { EmojiPicker::Instance().ApplyPendingScrollAdjust(); });
  }

  if (ui::Element* el = FindSectionElement(category_id)) {
    el->ScrollIntoView(true);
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
