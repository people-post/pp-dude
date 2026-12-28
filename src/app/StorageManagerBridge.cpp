#include "app/StorageManagerBridge.h"

#include "present/settings/StorageManagerModel.h"
#include "common/runtime/AppRuntime.h"

#include <utility>

namespace pbr {

StorageManagerPorts MakeStorageManagerPorts(ConversationsFacade& facade, ChatFiles& files,
                                            std::function<std::string()> profile_data_dir) {
  StorageManagerPorts ports;
  ports.list_stored = [&files](std::function<void(std::vector<StoredAttachmentItem>)> done) {
    files.ListStoredAttachmentsAsync(std::move(done));
  };
  ports.releasable_bytes = [&files](std::vector<StoredAttachmentRef> items, std::function<void(uint64_t)> done) {
    files.ReleasableAttachmentBytesAsync(std::move(items), std::move(done));
  };
  ports.delete_local = [&files](std::vector<StoredAttachmentRef> items,
                                std::function<void(StoredAttachmentDeleteResult)> done) {
    files.DeleteLocalAttachmentsAsync(std::move(items), std::move(done));
  };
  ports.message_store_bytes = [&facade](std::function<void(uint64_t)> done) {
    facade.MessageStoreBytesAsync(std::move(done));
  };
  ports.profile_bytes = [profile_data_dir = std::move(profile_data_dir)](std::function<void(uint64_t)> done) {
    const std::string dir = profile_data_dir ? profile_data_dir() : std::string();
    AppRuntime::PostWorkerAndReplyOnUI<uint64_t>(
        WorkerLane::Normal, [dir]() -> uint64_t { return dir.empty() ? 0 : DirectoryByteSize(dir); },
        [done = std::move(done)](const uint64_t bytes) {
          if (done) {
            done(bytes);
          }
        });
  };
  ports.chat_names = [&facade]() {
    std::vector<StorageChatName> names;
    auto threads = facade.ListThreads();
    if (!threads) {
      return names;
    }
    names.reserve(threads->size());
    for (const Thread& thread : *threads) {
      const std::string seed = thread.kind == ThreadKind::Direct && !thread.peer_identity_value.empty()
                                   ? thread.peer_identity_value
                                   : thread.id;
      names.push_back({.thread_id = thread.id, .name = facade.ResolveThreadLabel(thread).title, .avatar_seed = seed});
    }
    return names;
  };
  ports.request_thumbnail = [&files](const std::string& thread_id, const std::vector<uint8_t>& content_hash,
                                     const std::string& mime, const uint64_t page_generation) {
    files.RequestGridThumbnail(thread_id, content_hash, mime, page_generation);
  };
  ports.cancel_thumbnails = [&files](const uint64_t page_generation) { files.CancelGridThumbnails(page_generation); };
  ports.thumbnail_path = [&files](const std::string& thread_id, const std::vector<uint8_t>& content_hash) {
    return files.GridThumbnailPath(thread_id, content_hash);
  };
  ports.open_item = [&files](const StoredAttachmentItem& item,
                             std::function<void(std::string path, bool needs_confirm)> done) {
    // Like a tap in the chat: the decrypt of a stored copy is blocking work, off the UI thread.
    AppRuntime::PostWorkerNormal([&files, item, done = std::move(done)]() mutable {
      std::string path;
      bool needs_confirm = false;
      if (auto view = files.AttachmentOpenPathForMessage(item.thread_id, item.message_id)) {
        path = std::move(*view);
        needs_confirm = files.AttachmentOpenNeedsConfirmForMessage(item.thread_id, item.message_id);
      } else if (auto image = files.AiImageViewPath(item.thread_id, item.content_hash, item.mime)) {
        path = std::move(*image); // a picture asked to the AI: no attachment message to read
      }
      AppRuntime::PostUI([done = std::move(done), path = std::move(path), needs_confirm]() mutable {
        if (done) {
          done(std::move(path), needs_confirm);
        }
      });
    });
  };
  ports.set_on_changed = [&files](std::function<void()> on_changed) {
    files.SetOnStoredAttachmentsChanged(std::move(on_changed));
  };
  ports.set_on_thumbnail_ready =
      [&files](std::function<void(const std::string& thread_id, const std::vector<uint8_t>& content_hash)> on_ready) {
        files.SetOnGridThumbnailReady(std::move(on_ready));
      };
  ports.run_later = [](const std::chrono::milliseconds delay, std::function<void()> task) {
    AppRuntime::ScheduleCoordinatorOneShot(delay,
                                           [task = std::move(task)]() mutable { AppRuntime::PostUI(std::move(task)); });
  };
  return ports;
}

} // namespace pbr
