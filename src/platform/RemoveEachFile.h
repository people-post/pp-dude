#pragma once

#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

namespace pp::dude::platform {

/**
 * Removes `path` and everything under it, each file tried on its own: a file that is refused stays, and every other
 * one still goes. A link is removed as itself, never followed. On Windows, a file refused for a handle someone else has
 * open is tried again after short waits, about 0.13 s at most for the whole call (the waits of pp-cpp-common's atomic
 * rename); elsewhere a refusal is final.
 *
 * Returns how many files stayed: 0 when nothing is left at `path` (or nothing was there). A folder that cannot be read
 * counts as one; an empty folder that stays counts as none. The waits are per call, so it is never called under a lock.
 */
size_t RemoveEachFile(const std::filesystem::path& path);

/** RemoveEachFile for each of `paths` in one call: the waits are shared by them all. */
size_t RemoveEachFile(const std::vector<std::filesystem::path>& paths);

/**
 * RemoveEachFile, and a warning in the log when something stayed: how many, of `what` (a few words naming the kind of
 * files, never a path or a name). For the places where nobody hears the answer; returns it too.
 */
size_t RemoveEachFileOrLog(const std::filesystem::path& path, std::string_view what);

} // namespace pp::dude::platform
