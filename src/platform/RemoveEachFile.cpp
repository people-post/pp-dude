#include "platform/RemoveEachFile.h"
#include "common/Logger.h"

#include <chrono>
#include <system_error>
#include <thread>
#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {

namespace fs = std::filesystem;

namespace {

/**
 * The waits of pp-cpp-common's atomic rename (AtomicFileWrite.cpp, kRenameRetries and Transient): what was refused is
 * tried again up to this many times, waiting 2, 4 … 64 ms. They are shared by the whole call: each round tries again
 * only what is left, so however many files are held the call waits about 0.13 s at most.
 */
constexpr int kRemoveRetries = 6;

/** The remove was refused for a handle someone else has open, one that closes soon. */
bool Transient(const std::error_code& ec) {
#ifdef _WIN32
  constexpr int kAccessDenied = 5;      // ERROR_ACCESS_DENIED
  constexpr int kSharingViolation = 32; // ERROR_SHARING_VIOLATION
  constexpr int kLockViolation = 33;    // ERROR_LOCK_VIOLATION
  return ec.category() == std::system_category() &&
         (ec.value() == kAccessDenied || ec.value() == kSharingViolation || ec.value() == kLockViolation);
#else
  (void)ec;
  return false;
#endif
}

/** One round over what is left at a path: each file tried once, a folder after what was in it. */
class Round {
public:
  /** How many files stayed under `path` (a folder that cannot be read counts as one; an empty folder as none). */
  size_t Tree(const fs::path& path) {
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(path, ec);
    if (status.type() == fs::file_type::not_found) {
      return 0;
    }
    if (ec) {
      retryable_ = retryable_ || Transient(ec);
      return 1; // cannot be told what it is: it stays
    }
    if (status.type() != fs::file_type::directory) {
      return Remove(path) ? 0 : 1; // a file, or a link removed as itself
    }
    std::vector<fs::path> children;
    for (fs::directory_iterator it(path, ec), end; !ec && it != end; it.increment(ec)) {
      children.push_back(it->path());
    }
    retryable_ = retryable_ || Transient(ec);
    size_t stayed = ec ? 1 : 0;
    for (const fs::path& child : children) {
      stayed += Tree(child);
    }
    if (stayed == 0) {
      Remove(path); // an empty folder that stays holds nothing: not counted
    }
    return stayed;
  }

  /** Whether a refusal in this round may pass after a wait. */
  bool Retryable() const { return retryable_; }

private:
  /** True when `path` is gone. */
  bool Remove(const fs::path& path) {
    std::error_code ec;
    fs::remove(path, ec);
    if (!ec) {
      return true;
    }
    retryable_ = retryable_ || Transient(ec);
    std::error_code status_ec;
    return fs::symlink_status(path, status_ec).type() == fs::file_type::not_found;
  }

  bool retryable_ = false;
};

} // namespace

size_t RemoveEachFile(const std::vector<fs::path>& paths) {
  const auto round = [&paths](bool& retryable) {
    Round one;
    size_t stayed = 0;
    for (const fs::path& path : paths) {
      if (!path.empty()) {
        stayed += one.Tree(path);
      }
    }
    retryable = one.Retryable();
    return stayed;
  };
  bool retryable = false;
  size_t stayed = round(retryable);
  for (int wait = 0; stayed > 0 && retryable && wait < kRemoveRetries; ++wait) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2 << wait));
    stayed = round(retryable);
  }
  return stayed;
}

size_t RemoveEachFile(const fs::path& path) {
  return RemoveEachFile(std::vector<fs::path>{path});
}

size_t RemoveEachFileOrLog(const fs::path& path, const std::string_view what) {
  const size_t stayed = RemoveEachFile(path);
  if (stayed > 0) {
    static logging::Logger log = logging::getLogger("RemoveEachFile");
    log.warning << stayed << " file(s) of " << what << " could not be removed";
  }
  return stayed;
}

} // namespace pp::dude::platform
