#include "view/settings/StorageModel.h"

#include "view/ContextMenuHost.h"
#include "view/DataEvent.h"
#include "view/shell/DataModelHost.h"
#include "common/runtime/AppRuntime.h"

#include <ui/data/DataModelHandle.h>
#include <ui/dom/Element.h>

#include <utility>

namespace pp::dude::view {

namespace {

constexpr const char* kModel = "settings";

} // namespace

StorageModel::StorageModel(StorageActions actions) : actions_(std::move(actions)) {}

void StorageModel::Bind(ui::DataModelConstructor& ctor) {
  if (auto segment = ctor.RegisterStruct<StorageSegment>()) {
    segment.RegisterMember("kind", &StorageSegment::kind);
    segment.RegisterMember("width", &StorageSegment::width);
    segment.RegisterMember("label", &StorageSegment::label);
  }
  if (auto chat = ctor.RegisterStruct<StorageChatRow>()) {
    chat.RegisterMember("name", &StorageChatRow::name);
    chat.RegisterMember("letter", &StorageChatRow::letter);
    chat.RegisterMember("summary", &StorageChatRow::summary);
    chat.RegisterMember("size", &StorageChatRow::size);
    chat.RegisterMember("tone", &StorageChatRow::tone);
  }
  if (auto cell = ctor.RegisterStruct<StorageCell>()) {
    cell.RegisterMember("thumb", &StorageCell::thumb);
    cell.RegisterMember("size", &StorageCell::size);
    cell.RegisterMember("video", &StorageCell::video);
    cell.RegisterMember("picked", &StorageCell::picked);
  }
  if (auto file = ctor.RegisterStruct<StorageFileRow>()) {
    file.RegisterMember("name", &StorageFileRow::name);
    file.RegisterMember("detail", &StorageFileRow::detail);
    file.RegisterMember("size", &StorageFileRow::size);
    file.RegisterMember("ext", &StorageFileRow::ext);
    file.RegisterMember("kind", &StorageFileRow::kind);
    file.RegisterMember("tile_name", &StorageFileRow::tile_name);
    file.RegisterMember("picked", &StorageFileRow::picked);
    file.RegisterMember("audio", &StorageFileRow::audio);
    file.RegisterMember("playing", &StorageFileRow::playing);
    file.RegisterMember("progress", &StorageFileRow::progress);
    file.RegisterMember("cover", &StorageFileRow::cover);
  }
  ctor.RegisterArray<std::vector<StorageSegment>>();
  ctor.RegisterArray<std::vector<StorageChatRow>>();
  ctor.RegisterArray<std::vector<StorageCell>>();
  ctor.RegisterArray<std::vector<StorageFileRow>>();

  ctor.Bind("storage_page", &state_.page);
  ctor.Bind("storage_ready", &state_.ready);
  ctor.Bind("storage_total_label", &state_.total_label);
  ctor.Bind("storage_segments", &state_.segments);
  ctor.Bind("storage_manage_label", &state_.manage_label);
  ctor.Bind("storage_manage_segments", &state_.manage_segments);
  ctor.Bind("storage_large_visible", &state_.large_visible);
  ctor.Bind("storage_large_count_label", &state_.large_count_label);
  ctor.Bind("storage_large_size_label", &state_.large_size_label);
  ctor.Bind("storage_chats", &state_.chats);
  ctor.Bind("storage_media_empty", &state_.media_empty);
  ctor.Bind("storage_items_title", &state_.items_title);
  ctor.Bind("storage_tab", &state_.tab);
  ctor.Bind("storage_tab_all_label", &state_.tab_all_label);
  ctor.Bind("storage_tab_picture_label", &state_.tab_picture_label);
  ctor.Bind("storage_tab_video_label", &state_.tab_video_label);
  ctor.Bind("storage_tab_file_label", &state_.tab_file_label);
  ctor.Bind("storage_cells", &state_.cells);
  ctor.Bind("storage_files", &state_.files);
  ctor.Bind("storage_list_empty", &state_.list_empty);
  ctor.Bind("storage_has_more", &state_.has_more);
  ctor.Bind("storage_selecting", &state_.selecting);
  ctor.Bind("storage_busy", &state_.busy);
  ctor.Bind("storage_has_selection", &state_.has_selection);
  ctor.Bind("storage_selection_label", &state_.selection_label);

  const auto call = [](const std::function<void()>& action) {
    return DataEvent<>([&action]() {
      if (action) {
        action();
      }
    });
  };
  const auto call_int = [](const std::function<void(int)>& action) {
    return DataEvent<int>([&action](const int index) {
      if (action) {
        action(index);
      }
    });
  };
  ctor.BindEventCallback("storage_open_manage", call(actions_.open_manage));
  ctor.BindEventCallback("storage_open_large", call(actions_.open_large));
  ctor.BindEventCallback("storage_open_chat", call_int(actions_.open_chat));
  ctor.BindEventCallback("storage_set_tab", DataEvent<std::string>([this](const std::string& kind) {
                           if (actions_.set_tab) {
                             actions_.set_tab(kind);
                           }
                         }));
  ctor.BindEventCallback("storage_tap_cell", call_int(actions_.tap_cell));
  ctor.BindEventCallback("storage_tap_file", call_int(actions_.tap_file));
  ctor.BindEventCallback("storage_load_more", call(actions_.load_more));
  ctor.BindEventCallback("storage_toggle_select", call(actions_.toggle_select));
  ctor.BindEventCallback("storage_back", call(actions_.back));
  ctor.BindEventCallback("storage_delete", call(actions_.delete_selected));

  if (!provider_registered_) {
    provider_registered_ = true;
    // A long press on a cell or file row selects it (no menu): the provider only notes which one.
    ContextMenuHost::Instance().RegisterProvider(
        [this, token = lifetime_.token(), snapshot = lifetime_.Snapshot()](const ContextMenuRequest& request) {
          if (!pp::Lifetime::Alive(token, snapshot) || state_.page != "items") {
            return std::vector<ContextMenuAction>{};
          }
          for (ui::Element* cur = request.target; cur != nullptr; cur = cur->GetParentNode()) {
            const char* attribute = cur->HasAttribute("storage-cell")   ? "storage-cell"
                                    : cur->HasAttribute("storage-file") ? "storage-file"
                                                                        : nullptr;
            if (attribute != nullptr) {
              int index = cur->GetAttribute<int>(attribute, -1);
              if (index >= 0 && cur->HasAttribute("storage-file")) {
                index += static_cast<int>(state_.cells.size()); // a file row follows the cells
              }
              // After the press is handled: the rows re-render.
              AppRuntime::PostUI(lifetime_.Bind([this, index]() {
                if (actions_.long_press) {
                  actions_.long_press(index);
                }
              }));
              break;
            }
          }
          return std::vector<ContextMenuAction>{};
        });
  }
}

void StorageModel::DirtyAll() {
  auto& host = DataModelHost::Instance();
  for (const char* key : {"storage_page",
                          "storage_ready",
                          "storage_total_label",
                          "storage_segments",
                          "storage_manage_label",
                          "storage_manage_segments",
                          "storage_large_visible",
                          "storage_large_count_label",
                          "storage_large_size_label",
                          "storage_chats",
                          "storage_media_empty",
                          "storage_items_title",
                          "storage_tab",
                          "storage_tab_all_label",
                          "storage_tab_picture_label",
                          "storage_tab_video_label",
                          "storage_tab_file_label",
                          "storage_cells",
                          "storage_files",
                          "storage_list_empty",
                          "storage_has_more",
                          "storage_selecting",
                          "storage_busy",
                          "storage_has_selection",
                          "storage_selection_label"}) {
    host.Dirty(kModel, key);
  }
}

void StorageModel::DirtyCells() {
  DataModelHost::Instance().Dirty(kModel, "storage_cells");
}

void StorageModel::DirtyFiles() {
  DataModelHost::Instance().Dirty(kModel, "storage_files");
}

} // namespace pp::dude::view
