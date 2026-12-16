#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {

/**
 * The app's licences file (pp-specs cpp-source-layout CS023), as cmake/ThirdPartyNotices.cmake joins it: pp-dude's
 * THIRD_PARTY_NOTICES.md and every pinned repository's, each part after a marker line
 * `<!-- third-party-notices: <repo> <tag> -->`. In a part, each `### <name>` under `## Shipped` is one component, up
 * to the next heading of level 1 to 3; its licence texts are fenced. Me → Help → Open-source licences reads it.
 */
inline constexpr const char* kThirdPartyNoticesAsset = "licenses/THIRD_PARTY_NOTICES.md";

/** One shipped component: the part it is in ("pp-cpp-ui v0.9.3"), its name, and its section's bytes in the file. */
struct ThirdPartyNotice {
  std::string part;
  std::string name;
  size_t begin = 0; ///< after its heading line
  size_t end = 0;
};

/**
 * The shipped components in file order. Headings inside fences do not count; a component under "## Build and test
 * only" is not listed (it is not in the app). Text before the first marker counts as one part named "".
 */
std::vector<ThirdPartyNotice> IndexThirdPartyNotices(std::string_view joined);

/**
 * A section's text as plain paragraphs, for showing one at a time: split at blank lines, fence lines dropped, and
 * outside fences the Markdown marks (`**`, backticks, `#### `) taken off. Lines inside a paragraph stay as lines.
 */
std::vector<std::string> ThirdPartyNoticeParagraphs(std::string_view section);

} // namespace pp::dude::present
