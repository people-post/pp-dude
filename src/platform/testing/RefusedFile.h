#pragma once
// Tests only: a file whose remove is refused, made the platform's way. On Windows the file is held open: the C runtime
// opens a stream without delete sharing, so a remove answers a sharing violation until it closes (and no <windows.h>
// comes into the tests that include this). Elsewhere its folder loses write permission (root ignores that). Either way
// Holds() asks whether the refusal is real, and a test asserts it before it counts on it.

#include <filesystem>
#include <fstream>
#include <system_error>

#ifndef _WIN32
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
    held_.open(file, std::ios::binary);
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
    // A rename needs delete access to the file, as a remove does: a sharing violation (32) says the stream refuses it.
    // A rename that goes is put back, and the refusal is not made here.
    if (!held_.is_open()) {
      return false;
    }
    std::filesystem::path moved = file_;
    moved += ".probe";
    std::error_code ec;
    std::filesystem::rename(file_, moved, ec);
    if (!ec) {
      std::filesystem::rename(moved, file_, ec);
      return false;
    }
    return ec.value() == 32;
#else
    // The folder takes no new file, so it lets none go either (root ignores the permission: no refusal there).
    std::ofstream probe(file_.parent_path() / "probe");
    return !probe && geteuid() != 0;
#endif
  }

  void Release() {
#ifdef _WIN32
    held_.close();
#else
    std::error_code ec;
    std::filesystem::permissions(file_.parent_path(), std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, ec);
#endif
  }

private:
  std::filesystem::path file_;
#ifdef _WIN32
  std::ifstream held_;
#endif
};

} // namespace pp::dude::platform::test_files
