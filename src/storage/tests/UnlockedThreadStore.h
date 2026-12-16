#pragma once

#include "storage/SqliteThreadStore.h"

#include <memory>
#include <string>
#include "storage/types/Names.h"

namespace pp::core::test {
using namespace ::pp::dude::storage;

/** A data key for a test profile. */
inline ByteVector TestStoreDek() {
  ByteVector dek(32);
  for (size_t i = 0; i < dek.size(); ++i) {
    dek[i] = static_cast<uint8_t>(0x50 + i);
  }
  return dek;
}

/** A thread store as the app has it after unlock: given the profile's data key, so its chat store is open. */
inline std::unique_ptr<SqliteThreadStore> MakeUnlockedThreadStore(const std::string& data_dir) {
  auto store = std::make_unique<SqliteThreadStore>(data_dir);
  (void)store->SetDek(TestStoreDek());
  return store;
}

} // namespace pp::core::test
