// A message's two times on SQLite (ThreadMessage::timestamp and received_at), and a message that fills a gap: comms'
// cases for every thread store (conversation/testing/ThreadTimesConformance.h).
#include "conversation/testing/ThreadTimesConformance.h"
#include "storage/SqliteThreadStore.h"

#include "UnlockedThreadStore.h"
#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

using ::pp::conversation::ThreadTimesConformance;
using ::pp::conversation::ThreadTimesKind;
using ::pp::conversation::ThreadTimesKindName;

/** A store on a folder of its own, open as after unlock; the folder goes with it. */
class FolderStore : public SqliteThreadStore {
public:
  explicit FolderStore(std::filesystem::path dir) : SqliteThreadStore(dir.string()), dir_(std::move(dir)) {
    (void)SetDek(core::test::TestStoreDek());
  }
  ~FolderStore() override {
    Flush();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }
  FolderStore(const FolderStore&) = delete;
  FolderStore& operator=(const FolderStore&) = delete;

private:
  std::filesystem::path dir_;
};

std::shared_ptr<IThreadStore> MakeStore() {
  return std::make_shared<FolderStore>(std::filesystem::temp_directory_path() /
                                       ("pp_thread_times_" + util::GenerateUuid()));
}

INSTANTIATE_TEST_SUITE_P(Sqlite, ThreadTimesConformance, ::testing::Values(ThreadTimesKind{"Sqlite", MakeStore}),
                         ThreadTimesKindName);

} // namespace
} // namespace pp::dude::storage
