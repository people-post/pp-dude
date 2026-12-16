#include "view/shell/FontFaces.h"

#include "common/Logger.h"

#include <ui/Core.h>
#include <ui/base/FileInterface.h>

#include <cstddef>
#include <map>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {
namespace {

auto& log() {
  static auto logger = logging::getLogger("FontFaces");
  return logger;
}

/** Process-lifetime buffer for a font file (valid until after ui::Shutdown). Empty when it could not be read. */
const std::vector<ui::byte>& FontFileBytes(const std::string& path) {
  static std::map<std::string, std::vector<ui::byte>> buffers;
  auto [it, added] = buffers.try_emplace(path);
  auto& bytes = it->second;
  if (!added) {
    return bytes;
  }

  ui::FileInterface* files = ui::GetFileInterface();
  if (files == nullptr) {
    log().warning << "Deferred font load failed: no FileInterface (" << path << ")";
    return bytes;
  }

  const ui::FileHandle handle = files->Open(path);
  if (!handle) {
    log().warning << "Deferred font load failed: open " << path;
    return bytes;
  }

  const size_t length = files->Length(handle);
  if (length == 0) {
    files->Close(handle);
    log().warning << "Deferred font load failed: empty " << path;
    return bytes;
  }

  bytes.resize(length);
  const size_t read = files->Read(bytes.data(), length, handle);
  files->Close(handle);
  if (read != length) {
    bytes.clear();
    log().warning << "Deferred font load failed: short read " << path;
    return bytes;
  }

  log().info << "Loaded font file once (" << (length / (1024 * 1024)) << " MiB): " << path;
  return bytes;
}

} // namespace

bool LoadFallbackFaceFromFile(const std::string& path, const std::string& family, const int weight,
                              const int face_index) {
  const auto& bytes = FontFileBytes(path);
  return !bytes.empty() &&
         ui::LoadFontFace(ui::Span<const ui::byte>(bytes.data(), bytes.size()), family, ui::Style::FontStyle::Normal,
                          static_cast<ui::Style::FontWeight>(weight), true /*fallback_face*/, face_index);
}

bool LoadFallbackFaceFile(const std::string& path) {
  return ui::LoadFontFace(path, true);
}

} // namespace pp::dude::view
