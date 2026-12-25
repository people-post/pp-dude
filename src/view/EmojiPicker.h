#pragma once

#include "view/EmojiCatalog.h"
#include "view/EmojiKeyboardGrid.h"
#include "view/EmojiRecentsPorts.h"
#include "common/Module.h"
#include "view/FlowCoordinatorPorts.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"

#include <ui/base/ObserverPtr.h>
#include <ui/data/DataModelHandle.h>
#include <ui/dom/Event.h>
#include <ui/dom/EventListener.h>
#include <ui/base/Types.h>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class Element;
} // namespace ui

namespace pp::dude::view {

class EmojiPicker : public Module {
public:
  enum class Mode { Insert, React };

  struct RailTab {
    ui::String id;
    /** The tab's icon, from emoji_picker.rml. */
    ui::String icon;
    bool active = false;
  };

  struct Cell {
    ui::String glyph;
  };

  /** A category in the picker's list (the desktop's panel, the reaction sheet). */
  struct Section {
    ui::String id;
    ui::String element_id;
    ui::String label;
    std::vector<Cell> cells;
  };

  EmojiPicker();
  ~EmojiPicker() override = default;

  static void InstallInstance(EmojiPicker& controller);
  static void ClearInstance();
  static EmojiPicker& Instance();

  void BindShellNavigation(ShellNavigationPorts ports);
  void BindShellFeedback(ShellFeedbackPorts ports);
  void BindFlowCoordinator(FlowCoordinatorPorts ports);
  /** Where the "Recent" row comes from and where a pick is recorded. */
  void BindRecents(EmojiRecentsPorts ports);

  bool RegisterModel(ui::Context* context);

  /** The text field an Insert picker types into. */
  struct InsertTarget {
    /** The field's element id: a press in it, or the emoji key again, brings the keyboard back to it. */
    std::string field_id;
    /** Adds one emoji at the field's end; `restore_focus` once the picker closed (the desktop's panel). */
    std::function<void(const std::string& emoji, bool restore_focus)> insert;
    /** The phone panel's delete key: removes the field's last character (a whole emoji, flags and families too). */
    std::function<void()> erase_last;
  };

  /**
   * Phones: the emoji keyboard, in the on-screen keyboard's place and at its height, until the emoji key (a keyboard
   * key while the panel is up) or a press in the field brings the keyboard back. Desktop: a panel that closes on a pick.
   */
  void OpenInsert(InsertTarget target);
  /**
   * Phones: the same emoji keyboard, with no delete key (Hongwei 2026-12-24); a pick reacts and closes it, as does a
   * press anywhere else. Desktop: the panel.
   */
  void OpenReact(std::string message_id, std::function<void(std::string emoji)> on_pick);
  void Close();
  /** The phone's emoji keyboard: closes it and brings the keyboard up in its field. */
  void CloseToKeyboard();
  /** After each frame's layout (Application): the emoji keyboard's grid element gets its emoji; in the list, a tapped
      category is scrolled to, and the view kept in place when categories were loaded or unloaded before it, once
      those are laid out. */
  void AfterLayout();
  /** Keeps the recent emoji tapped so far (the app's move to the background, its quit); closing does it too. */
  void FlushRecents();
  /** Shown as an overlay or as the keyboard-area panel. */
  bool IsOpen() const { return layer_id_ >= 0 || bottom_chrome_mode_; }

  /**
   * Grow-ahead + unload-behind window for emoji sections.
   * `end` never shrinks below `prev_end` so scroll can reach categories below.
   * `begin` tracks behind `center` so far-above sections can unload.
   */
  static void ComputeSectionWindow(int center_index, int section_count, int span, int prev_end, int& begin_out,
                                   int& end_out);

private:
  void OpenOverlayPresentation();
  void OpenBottomChromePresentation();
  void RegisterFlow();
  void OnFlowDismissed();
  void ResetState();
  void RebuildModel();
  void DirtyAll();
  std::vector<std::string> LoadRecent() const;
  void OnEmojiPicked(const std::string& glyph);
  void EraseLast();
  void UpdateActiveFromScroll();
  /** The emoji keyboard's: the category of the column at the view's left edge. */
  int KeyboardActiveIndex(ui::Element& body);
  /** The tabs, the category and its name for category `active_index`; true when anything changed. */
  bool SetActive(int active_index);
  void ScrollToCategory(const std::string& category_id);
  /** The active category's name over the emoji keyboard; true when it changed. */
  bool SetActiveLabel(int active_index);
  void PickAt(ui::Event& event);
  /** The emoji keyboard's press preview: the pressed emoji, bigger, in a bubble over its place (as the iPhone's). */
  void ShowKeyPopup(ui::Event& event);
  /** Gone when the finger lifts, though a quick tap still shows it kKeyPopupMinimum; `now`: at once (a scroll). */
  void HideKeyPopup(bool now);
  void EnsureWindowAround(int center_index);
  void ApplyPendingScrollAdjust();
  bool IsBottomChromeEmojiOpen() const;
  ui::Element* FindById(const std::string& id) const;
  /** The emoji keyboard's scrolling body or the list's. */
  ui::Element* FindScrollBody() const;
  ui::Element* FindSectionElement(const std::string& category_id) const;

  static void SelectEmojiCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args);
  static void PickEmojiCallback(ui::DataModelHandle, ui::Event& event, const ui::VariantList&);
  static void PressEmojiCallback(ui::DataModelHandle, ui::Event& event, const ui::VariantList&);
  static void ReleaseEmojiCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);
  static void SelectCategoryCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args);
  static void OnScrollCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);
  static void CancelCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);
  static void EraseLastCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);

  /**
   * While the phone's emoji keyboard is up: a press in its field switches to the keyboard, a press on the transcript
   * closes it; for a reaction, a press anywhere outside it closes it and goes on. One bubbling listener on the
   * document.
   */
  class PanelTaps : public ui::EventListener {
  public:
    explicit PanelTaps(EmojiPicker& owner) : owner_(owner) {}
    ~PanelTaps() override { Detach(); }
    void Attach(ui::Element* document);
    void Detach();
    void ProcessEvent(ui::Event& event) override;

  private:
    EmojiPicker& owner_;
    ui::ObserverPtr<ui::Element> document_;
  };
  PanelTaps panel_taps_{*this};

  ui::Context* context_ = nullptr;
  int layer_id_ = -1;
  Mode mode_ = Mode::Insert;
  /** Shown as the emoji keyboard (phones and compact windows: the on-screen keyboard's place), not as a panel. */
  bool bottom_chrome_mode_ = false;
  std::string react_message_id_;
  InsertTarget insert_target_;
  std::function<void(std::string)> on_react_pick_;

  ui::String title_;
  ui::String active_category_;
  ui::String active_label_;
  std::vector<RailTab> rail_tabs_;
  /** The categories shown, fixed while the picker is up (a pick reorders the recent ones at the next open). */
  std::vector<EmojiCategory> categories_;
  /** The list's (the emoji keyboard has none: its grid draws them). */
  std::vector<Section> sections_;
  /** The emoji keyboard's emoji, drawn by its <emoji-grid>, which is this wide. */
  std::shared_ptr<const EmojiKeyboardGrid> keyboard_grid_;
  ui::String keyboard_width_ = "0dp";
  /** A tapped category and the scroll offset its jump made: it stays the active one there, though the scroll could not
      bring it to the left edge (the last categories). */
  std::optional<std::pair<int, float>> keyboard_jump_;
  /** The press preview (ShowKeyPopup): what it shows and where (px in .emoji-picker). */
  struct KeyPopup {
    bool shown = false;
    ui::String glyph;
    ui::String left = "0px";
    ui::String top = "0px";
    ui::String width = "0px";
    ui::String height = "0px";
  };
  KeyPopup key_popup_;
  std::chrono::steady_clock::time_point key_popup_since_;
  /** A quick tap's preview, still up till then (AfterLayout takes it down). */
  std::optional<std::chrono::steady_clock::time_point> key_popup_until_;
  /** App-side window: cells bound for [window_begin, window_end); grow end on scroll, unload above. */
  int window_begin_ = 0;
  int window_end_ = 0;
  /** Scroll restore after unloading sections before the viewport (the list's height shrinks): its scroll height and
      top before. */
  std::optional<float> pending_scroll_extent_before_;
  std::optional<float> pending_scroll_offset_before_;
  /** In the list, a category tapped, scrolled to once its sections are laid out (AfterLayout); till then the scroll the
      layout makes is no reader's (UpdateActiveFromScroll waits). */
  std::optional<std::string> jump_to_;

  ShellNavigationPorts shell_navigation_;
  ShellFeedbackPorts shell_feedback_;
  FlowCoordinatorPorts flow_coordinator_;
  EmojiRecentsPorts recents_;

  static EmojiPicker* installed_instance_;
};

} // namespace pp::dude::view
