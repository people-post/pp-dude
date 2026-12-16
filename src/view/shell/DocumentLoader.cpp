#include "view/shell/DocumentLoader.h"
#include "view/ViewSystem.h"

#include "view/shell/RmlMount.h"

#include <ui/dom/Context.h>
#include <ui/dom/ElementDocument.h>
#include "view/types/Names.h"

namespace pp::dude::view {

namespace {
ui::ElementDocument* g_active = nullptr;
}

ui::ElementDocument* DocumentLoader::LoadFile(ui::Context* context, const std::string& path) {
  if (!context) {
    return nullptr;
  }
  std::string raw;
  if (!ReadViewAsset(path, raw) || raw.empty()) {
    return nullptr;
  }
  const std::string localized = ViewDocumentText(raw);
  // Preserve path as source_url so relative RCSS/asset hrefs resolve like LoadDocument(path).
  return LoadFromMemory(context, localized, path);
}

ui::ElementDocument* DocumentLoader::LoadFromMemory(ui::Context* context, const std::string& rml,
                                                    const std::string& source_url) {
  if (!context) {
    return nullptr;
  }
  CloseActive(context);
  auto* document = context->LoadDocumentFromMemory(rml, source_url);
  if (document) {
    document->Show();
    g_active = document;
  }
  return document;
}

bool DocumentLoader::MountFragment(ui::Element* container, const std::string& rml, MountOptions opts) {
  return RmlMount::MountInner(container, rml, opts);
}

void DocumentLoader::CloseActive(ui::Context* context) {
  if (g_active) {
    RmlMount::ClearDocumentStyleState(g_active);
    g_active->Close();
    g_active = nullptr;
  }
  (void)context;
}

} // namespace pp::dude::view
