#pragma once

#include "present/settings/SettingsCommands.h"
#include "present/settings/StorageManagerModel.h"
#include "view/shell/ShellFeedbackPorts.h"
#include "view/shell/ShellNavigationPorts.h"
#include "view/settings/StorageModel.h"
#include "common/Lifetime.h"
#include "messaging/voice/AudioFilePlayer.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace ui {
class DataModelConstructor;
}

namespace pp::dude::present {

/**
 * Me → Storage (DEV/PLAN-storage-manager.md): the usage bar on the first page, "Manage storage" (chats by size,
 * files over 5 MB) and one chat's photos / videos / files with select-and-delete. The first page is the storage
 * section; Manage storage (storage_manage.rml) and a chat's items (storage_items.rml) are pages pushed over it
 * (`storage_page`: main / manage / items), so their back is the stack's (button, swipe, system back, Escape). Select
 * mode is the items page's own: Cancel ends it, a back leaves the page. Its fields are part of the settings model;
 * the ports are the controller's, read when used.
 *
 * UI thread.
 */
class StorageManagerController {
public:
  using Segment = StorageSegment;
  using ChatRow = StorageChatRow;
  using Cell = StorageCell;
  using FileRow = StorageFileRow;

  /** `visible`: the storage section shows now (changes are counted again only then). */
  StorageManagerController(const SettingsCommands& commands, const ShellNavigationPorts& navigation,
                           const ShellFeedbackPorts& feedback, std::function<bool()> visible);
  ~StorageManagerController(); // stops a sound still playing and hands the audio session back

  /** Its fields and events in the settings model; also the long press that starts selecting. */
  void Bind(ui::DataModelConstructor& ctor);
  /** The storage section was chosen: back to its first page, nothing selected, everything counted again. */
  void Enter();
  /** Another section was chosen: the deeper pages close. */
  void Reset();
  /** A pushed page went (its back, a swipe, the section closing): Storage shows the page under it. */
  void OnPagePopped(const std::string& key, int page_id);
  /** The stack bar's title for Storage's page `key`; "" for another view. */
  std::string PageTitle(const std::string& key) const;

  void OpenManage();
  void OpenLarge();
  void OpenChat(int index);
  void SetTab(const std::string& kind);
  void TapCell(int index);
  void TapFile(int index);
  void LoadMore();
  /** "Select" / "Cancel". */
  void ToggleSelect();
  /** Long press on a cell (or a file row): selecting starts with it picked. */
  void PickByLongPress(int index);
  void DeleteSelected();

  const std::string& Page() const { return view().page; }
  const std::string& Tab() const { return view().tab; }
  bool Selecting() const { return view().selecting; }
  bool Busy() const { return view().busy; }
  size_t SelectedCount() const { return selected_.size(); }
  const std::vector<Cell>& Cells() const { return view().cells; }
  const std::vector<FileRow>& Files() const { return view().files; }
  const std::vector<ChatRow>& Chats() const { return view().chats; }
  std::string SelectionLabel() const { return view().selection_label.c_str(); }

private:
  struct Counts;

  void OnChanged();
  void OnThumbnailReady(const std::string& thread_id, const std::vector<uint8_t>& content_hash);
  void Follow(StorageRecomputeGate::Decision decision);
  void StartRecompute();
  void ApplyCounts(Counts counts);
  void BuildOverviewRows();
  void EnterItems();
  void LeaveItems();
  void NewGeneration();
  void BuildPageItems();
  void BuildCells();
  void RefreshThumbnails();
  void TogglePicked(int index);
  void SelectionChanged();
  void UpdateSelectionLabel();
  void EnterSelect();
  void ExitSelect();
  void OpenItem(const StoredAttachmentItem& item);
  /** A sound file's row was tapped: play, pause or resume it in place (one at a time; it stops when the page goes). */
  void ToggleAudio(const StoredAttachmentItem& item);
  void StopAudio();
  void OnAudioEnded(uint64_t serial, VoicePlayEnd end);
  /** Puts the playing state into the file rows (after a rebuild, a tick, an end). */
  void ApplyAudioToRows();
  IAudioFilePlayer* AudioPlayer();
  void PerformDelete(std::vector<StoredAttachmentRef> refs);
  /** Closes pushed page `page_id` (and the pages over it), forgotten first so its notice is not taken for a back. */
  void ClosePage(int& page_id);
  std::vector<StoredAttachmentItem> SelectedItems() const;
  void DirtyAll();

  const SettingsCommands& commands_;
  const ShellNavigationPorts& navigation_;
  const ShellFeedbackPorts& feedback_;
  std::function<bool()> visible_;
  pp::Lifetime lifetime_;
  bool on_changed_installed_ = false;
  bool on_thumbnail_ready_installed_ = false;

  // Data.
  std::vector<StoredAttachmentItem> all_items_;
  StorageOverview overview_;
  StorageHashUses hash_uses_; // all_items_ by hash: a selection is weighed from it
  StorageUsage usage_;
  std::vector<StorageChatName> names_;
  std::vector<std::string> chat_ids_; // the chat rows' order
  StorageRecomputeGate gate_;
  uint64_t refresh_seq_ = 0;

  // Page state.
  /** The pushed pages (-1 none). */
  int manage_page_id_ = -1;
  int items_page_id_ = -1;
  bool items_large_ = false;
  std::string items_thread_;
  std::vector<StoredAttachmentItem> page_all_;  // the open chat's items (or the large list), every kind
  std::vector<StoredAttachmentItem> tab_items_; // the open tab's, in display order
  size_t shown_ = kStoragePageSize;
  uint64_t generation_ = 0;
  std::set<std::string> requested_; // thumbnails asked for in this generation
  std::set<std::string> selected_;  // content hashes on the open page
  std::optional<uint64_t> releasable_;
  std::set<std::string> opening_;
  // The sound file playing on the page.
  std::unique_ptr<IAudioFilePlayer> audio_;
  bool audio_made_ = false;
  std::string audio_key_; // thread + hash of the file playing or paused ("" none)
  bool audio_paused_ = false;
  int64_t audio_position_ms_ = 0;
  int64_t audio_duration_ms_ = 0;
  uint64_t audio_serial_ = 0;

  /** The pages as the settings model shows them; the page, the tab and select mode are read back from it. */
  StorageModel model_;
  StorageState& view() { return model_.state(); }
  const StorageState& view() const { return model_.state(); }
};

} // namespace pp::dude::present
