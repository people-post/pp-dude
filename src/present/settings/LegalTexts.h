#pragma once

#include "present/document/Document.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace pp::dude::present {

/**
 * Me → Help → Terms of Use and Privacy Policy: the app's own texts, shipped as Markdown under assets/legal/ (to be
 * written before a release; placeholders until then). `<name>.<language>.md` is read for a language that has one, else
 * `<name>.md`. The controller opens the result on a document page.
 */
class LegalTexts {
public:
  /** Reads the asset at `path` (relative to the assets folder) into `out`; false when it is not there. */
  using Reader = std::function<bool(const std::string& path, std::string& out)>;

  /** The default reads the app's assets. */
  explicit LegalTexts(Reader read = {});

  /**
   * "terms" or "privacy" in `language` (a resolved tag: "en", "zh-Hans"), titled `title`; nullopt for any other name.
   * A text with no file reads as an empty document (the page says there is nothing to show).
   */
  std::optional<Document> Open(std::string_view name, std::string_view language, std::string title) const;

private:
  Reader read_;
};

} // namespace pp::dude::present
