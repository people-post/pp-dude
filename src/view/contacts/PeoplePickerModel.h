#pragma once

#include "view/TapAnchor.h"

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class Context;
class DataModelConstructor;
} // namespace ui

namespace pp::dude::view {

/** One person (or account) row of the picker. */
struct PeoplePickerRow {
  std::string id;
  std::string title;
  std::string subtitle;
  bool selected = false;
  bool locked = false;
  /** Greyed out and not pickable (the group is full). */
  bool disabled = false;
};

/** One thing of the "Forward to" strip as the page binds it. */
struct PeoplePickerPreviewItem {
  std::string icon;
  std::string thumb;
  std::string label;
  bool grey = false;
};

/** One name of the member summary on the name step. */
struct PeoplePickerMemberRow {
  std::string title;
};

/** What the people picker shows; its owner fills it and calls Dirty*. */
struct PeoplePickerState {
  std::vector<PeoplePickerPreviewItem> preview_items;
  std::string preview_note;
  std::string choose_refusal;
  std::vector<PeoplePickerRow> rows;
  std::vector<PeoplePickerMemberRow> member_summary;
  std::string search_query;
  std::string title;
  std::string step;
  std::string group_title;
  std::string group_title_help;
  std::string cta_label;
  bool cta_enabled = false;
  std::string empty_hint;
  std::string full_hint;
  std::string invite_hint;
  bool show_checks = true;
  bool show_cta = true;
  bool show_add_members = false;
  bool show_preview = false;
  std::string preview_text;
  bool choose_mode = false;
  /** PeoplePickerHasSteps: choose, then name the group; on phones the sheet's own bar is over both steps. */
  bool has_steps = false;
  bool show_call_video_option = false;
  bool call_video_allowed = false;
};

/** What the people picker lets the user do; its owner implements it. */
struct PeoplePickerActions {
  /** A row tapped: `id` is its id; a menu for it (the member list's) opens at `at`. */
  std::function<void(const std::string& id, MenuAnchor at)> tap_row;
  /** The search field changed (the model holds the new text). */
  std::function<void()> search_changed;
  std::function<void()> confirm;
  std::function<void()> cancel;
  std::function<void()> back;
  std::function<void()> create_group;
  std::function<void()> add_members;
};

/** The people picker as the "people_picker" data model shows it. UI thread. */
class PeoplePickerModel {
public:
  explicit PeoplePickerModel(PeoplePickerActions actions);

  bool RegisterModel(ui::Context* context);
  PeoplePickerState& state() { return state_; }
  const PeoplePickerState& state() const { return state_; }
  /** Every field the picker's steps change redrawn. */
  void DirtyAll();
  void Dirty(const char* key);

private:
  PeoplePickerActions actions_;
  PeoplePickerState state_;
};

} // namespace pp::dude::view
