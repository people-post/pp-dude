#pragma once

#include "view/EmojiCatalog.h"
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

#include <functional>
#include <optional>
#include <string>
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
    ui::String glyph;
    bool active = false;
  };

  struct Cell {
    ui::String glyph;
  };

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
  /** On phones a page sheet that opens at about a third of the screen (Kenneth 2026-11-05 原话 81). */
  void OpenReact(std::string message_id, std::function<void(std::string emoji)> on_pick);
  void Close();
  /** The phone's emoji keyboard: closes it and brings the keyboard up in its field. */
  void CloseToKeyboard();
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
  void ScrollToCategory(const std::string& category_id);
  void EnsureWindowAround(int center_index);
  void ApplyPendingScrollAdjust();
  bool IsBottomChromeEmojiOpen() const;
  ui::Element* FindById(const std::string& id) const;
  ui::Element* FindScrollBody() const;
  ui::Element* FindSectionElement(const std::string& category_id) const;

  static void SelectEmojiCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args);
  static void SelectCategoryCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList& args);
  static void OnScrollCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);
  static void CancelCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);
  static void EraseLastCallback(ui::DataModelHandle, ui::Event&, const ui::VariantList&);

  /**
   * While the phone's emoji keyboard is up: a press in its field switches to the keyboard, a press on the transcript
   * closes it. One bubbling listener on the document.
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
  /** True when Insert used mobile/compact bottom-chrome (IME slot) presentation. */
  bool bottom_chrome_mode_ = false;
  std::string react_message_id_;
  InsertTarget insert_target_;
  std::function<void(std::string)> on_react_pick_;

  ui::String title_;
  ui::String active_category_;
  std::vector<RailTab> rail_tabs_;
  std::vector<Section> sections_;
  /** App-side window: cells bound for [window_begin, window_end); grow end on scroll, unload above. */
  int window_begin_ = 0;
  int window_end_ = 0;
  /** Scroll restore after unloading sections above the viewport (height shrink). */
  std::optional<float> pending_scroll_height_before_;
  std::optional<float> pending_scroll_top_before_;

  ShellNavigationPorts shell_navigation_;
  ShellFeedbackPorts shell_feedback_;
  FlowCoordinatorPorts flow_coordinator_;
  EmojiRecentsPorts recents_;

  static EmojiPicker* installed_instance_;
};

} // namespace pp::dude::view
