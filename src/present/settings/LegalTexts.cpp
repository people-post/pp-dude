#include "present/settings/LegalTexts.h"

#include "platform/AssetIO.h"
#include "platform/IAssetLocator.h"

#include <utility>

namespace pp::dude::present {

LegalTexts::LegalTexts(Reader read) : read_(std::move(read)) {
  if (!read_) {
    read_ = [](const std::string& path, std::string& out) {
      return platform::AssetIO::ReadText(platform::IAssetLocator::Instance().Resolve(path), out);
    };
  }
}

std::optional<Document> LegalTexts::Open(const std::string_view name, const std::string_view language,
                                         std::string title) const {
  if (name != "terms" && name != "privacy") {
    return std::nullopt;
  }
  const std::string base = "legal/" + std::string(name);
  Document document{std::move(title), DocumentFormat::Markdown, {}};
  if (!read_(base + "." + std::string(language) + ".md", document.bytes) && !read_(base + ".md", document.bytes)) {
    document.bytes.clear();
  }
  return document;
}

} // namespace pp::dude::present
