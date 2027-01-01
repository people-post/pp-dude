#include "storage/SqliteThreadSchema.h"
#include "core/base/PathUtf8.h"
#include "platform/RemoveEachFile.h"
#include "common/Logger.h"

#include <sqlite3.h>

#include <filesystem>
#include <fstream>
#include <string>
#include "storage/types/Names.h"

namespace pp::dude::storage {

size_t RemoveChatStoreFiles(const std::string& data_dir) {
  const std::filesystem::path mark = PathFromUtf8(SqliteChatStoreResetMark(data_dir));
  {
    // Written first: if the app stops halfway, the next open still knows the old store is not to be read.
    std::ofstream out(mark, std::ios::trunc);
    if (!out) {
      // Without it, what stays is not kept out at the next open: a chat folder left may be taken in as a chat.
      static logging::Logger log = logging::getLogger("ChatStoreReset");
      log.warning << "chat store reset: its mark could not be written";
    }
  }
  const size_t stayed = platform::RemoveEachFile(PathFromUtf8(SqliteThreadsRoot(data_dir)));
  if (stayed == 0) {
    std::error_code ec;
    std::filesystem::remove(mark, ec); // nothing of the old store is left to keep out
  }
  return stayed;
}

Roe<void> SqliteThreadExecSql(sqlite3* db, const char* sql) {
  char* err = nullptr;
  if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
    const std::string message = err ? err : "sqlite exec failed";
    sqlite3_free(err);
    return Error(message);
  }
  return {};
}

Roe<void> SqliteThreadApplyUserVersion(sqlite3* db, int version) {
  if (auto result = SqliteThreadExecSql(db, ("PRAGMA user_version = " + std::to_string(version) + ";").c_str());
      !result) {
    return result.error();
  }
  return {};
}

Roe<void> SqliteThreadConfigureDb(sqlite3* db) {
  if (auto result = SqliteThreadExecSql(db, "PRAGMA journal_mode=WAL;"); !result) {
    return result.error();
  }
  if (auto result = SqliteThreadExecSql(db, "PRAGMA foreign_keys=ON;"); !result) {
    return result.error();
  }
  // Sibling stores (calls' sessions and media keys) open short-lived connections to the same file
  // and create their own tables.
  sqlite3_busy_timeout(db, 5000);
  return {};
}

} // namespace pp::dude::storage
