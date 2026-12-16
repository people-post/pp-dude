// Messaging's tolerant-receive cases (messaging/testing/TolerantReceiveConformance.h) on the app's own storage: a newer
// app's message is kept on SQLite as received and reads back the same after a restart. Before, the store refused it
// ("Cannot encode unsupported ChatPayload") and the seq stalled.
#include "storage/SqliteThreadStore.h"
#include "messaging/testing/TolerantReceiveConformance.h"

#include "common/Utilities.h"
#include "core/crypto/CryptoConstants.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include "storage/types/Names.h"

namespace pp::dude::storage {
namespace {

ByteVector TestDek() {
  ByteVector dek(kDataEncryptionKeySize);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0x50 + i);
  }
  return dek;
}

/** A profile's thread store on SQLite in a directory of its own, opened again as after a restart. */
class SqliteThreads : public ThreadBackend {
public:
  SqliteThreads() : dir_(std::filesystem::temp_directory_path() / ("pp_storage_tolerant_" + util::GenerateUuid())) {
    Reopen();
  }
  ~SqliteThreads() override {
    store_.reset(); // before the directory goes (Windows holds open files)
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }
  IThreadStore& Store() override { return *store_; }
  void Reopen() override {
    store_.reset();
    store_ = std::make_unique<SqliteThreadStore>(dir_.string());
    EXPECT_TRUE(store_->SetDek(TestDek()));
  }

private:
  std::filesystem::path dir_;
  std::unique_ptr<SqliteThreadStore> store_;
};

INSTANTIATE_TEST_SUITE_P(Sqlite, TolerantReceiveConformance,
                         ::testing::Values(ThreadStoreKind{"Sqlite", [] { return std::make_unique<SqliteThreads>(); }}),
                         ThreadStoreKindName);

} // namespace
} // namespace pp::dude::storage
