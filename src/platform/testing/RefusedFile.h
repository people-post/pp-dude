#pragma once
// Tests only: a file whose remove is refused, made the platform's way. On Windows the file is held open without delete
// sharing; elsewhere its folder loses write permission (root ignores that, so Holds() says whether the refusal is real
// and a test asserts it before it counts on it).

#include <filesystem>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace pp::dude::platform::test_files {

inline void Touch(const std::filesystem::path& path) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << "x";
}

inline bool Exists(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::symlink_status(path, ec).type() != std::filesystem::file_type::not_found;
}

/**
 * A file whose remove is refused while this lives. Elsewhere than Windows the whole folder refuses, so a test puts the
 * file in a folder of its own.
 */
class RefusedFile {
public:
  explicit RefusedFile(const std::filesystem::path& file) : file_(file) {
    Touch(file);
#ifdef _WIN32
    // Open without FILE_SHARE_DELETE: DeleteFile answers a sharing violation until the handle closes.
    handle_ = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                          nullptr);
#else
    std::error_code ec;
    std::filesystem::permissions(file.parent_path(),
                                 std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
                                 std::filesystem::perm_options::replace, ec);
#endif
  }
  ~RefusedFile() { Release(); }
  RefusedFile(const RefusedFile&) = delete;
  RefusedFile& operator=(const RefusedFile&) = delete;

  /** Whether a remove of the file is refused now (asked without removing it). */
  bool Holds() const {
#ifdef _WIN32
    return handle_ != INVALID_HANDLE_VALUE;
#else
    // The folder takes no new file, so it lets none go either (root ignores the permission: no refusal there).
    std::ofstream probe(file_.parent_path() / "probe");
    return !probe && geteuid() != 0;
#endif
  }

  void Release() {
#ifdef _WIN32
    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
      handle_ = INVALID_HANDLE_VALUE;
    }
#else
    std::error_code ec;
    std::filesystem::permissions(file_.parent_path(), std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, ec);
#endif
  }

private:
  std::filesystem::path file_;
#ifdef _WIN32
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#endif
};

} // namespace pp::dude::platform::test_files
