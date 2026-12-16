#pragma once

#include "common/Lifetime.h"

#include <functional>
#include <string>
#include <vector>
#include "view/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::view {

/** One part of a usage bar: its kind (a CSS class), its width ("37%") and its legend. */
struct StorageSegment {
  std::string kind;
  std::string width;
  std::string label;
};

/** "Manage storage": one chat, by size. */
struct StorageChatRow {
  std::string name;
  std::string letter;
  std::string summary;
  std::string size;
  int tone = 0;
};

/** One photo or video in a chat's grid. */
struct StorageCell {
  std::string thumb;
  std::string size;
  bool video = false;
  bool picked = false;
};

/** One file in a chat's list (or the All tab's tiles). */
struct StorageFileRow {
  std::string name;
  std::string detail;
  std::string size;
  std::string ext;
  std::string kind;      // "audio" | "pdf" | "file": which icon the All tab's tile shows
  std::string tile_name; // the name cut to fit one line of a tile
  bool picked = false;
  /** A sound file: a tap plays it here (play / pause in the badge, the time in `detail`, the bar). */
  bool audio = false;
  bool playing = false;
  std::string progress; // "37%" while it plays or is paused, "" otherwise
  /** A sound file's cover from its own tags, "" none: its badge and tile. */
  std::string cover;
};

/** What Me → Storage shows; its owner fills it and calls Dirty*. */
struct StorageState {
  /** main / manage / items. */
  std::string page = "main";
  bool ready = false;
  std::string total_label;
  std::vector<StorageSegment> segments;
  std::string manage_label;
  std::vector<StorageSegment> manage_segments;
  bool large_visible = false;
  std::string large_count_label;
  std::string large_size_label;
  std::vector<StorageChatRow> chats;
  bool media_empty = false;
  std::string items_title;
  /** all / picture / video / file. */
  std::string tab = "all";
  std::string tab_all_label;
  std::string tab_picture_label;
  std::string tab_video_label;
  std::string tab_file_label;
  std::vector<StorageCell> cells;
  std::vector<StorageFileRow> files;
  bool list_empty = false;
  bool has_more = false;
  bool selecting = false;
  bool busy = false;
  bool has_selection = false;
  std::string selection_label;
};

/** What Me → Storage lets the user do; its owner implements it. */
struct StorageActions {
  std::function<void()> open_manage;
  std::function<void()> open_large;
  std::function<void(int index)> open_chat;
  std::function<void(const std::string& kind)> set_tab;
  std::function<void(int index)> tap_cell;
  std::function<void(int index)> tap_file;
  std::function<void()> load_more;
  /** "Select" / "Cancel". */
  std::function<void()> toggle_select;
  /** The page's back button. */
  std::function<void()> back;
  std::function<void()> delete_selected;
  /**
   * A long press on the items page: `index` counts the cells first, then the file rows. Called after the press is
   * handled, so the rows can re-render.
   */
  std::function<void(int index)> long_press;
};

/**
 * Me → Storage's three pages (main, manage, one chat's items) as the settings model shows them, and the long press
 * that starts selecting (no menu). UI thread.
 */
class StorageModel {
public:
  explicit StorageModel(StorageActions actions);

  /** Its fields and events in the settings model; the long press is listened for from the first call on. */
  void Bind(ui::DataModelConstructor& ctor);
  StorageState& state() { return state_; }
  const StorageState& state() const { return state_; }
  /** Every field redrawn. */
  void DirtyAll();
  /** The grid redrawn. */
  void DirtyCells();
  /** The file rows redrawn. */
  void DirtyFiles();

private:
  StorageActions actions_;
  StorageState state_;
  pp::Lifetime lifetime_;
  bool provider_registered_ = false;
};

} // namespace pp::dude::view
