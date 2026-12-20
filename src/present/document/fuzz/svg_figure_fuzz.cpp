// libFuzzer: the figure allowlist (ReadSvgFigure, projects/in-app-reader IR010) on any bytes as an inline svg, each
// figure it keeps checked (BlockChecks.h) and then drawn by the renderer the page uses (lunasvg), at a quarter of its
// size: what the allowlist lets through must not crash it, nor take it long (libFuzzer's -timeout), nor hold much
// memory (-rss_limit_mb).
#include "present/document/SvgFigure.h"
#include "present/document/fuzz/BlockChecks.h"

#include <lunasvg.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerInitialize(int* /*argc*/, char*** /*argv*/) {
  // As the app gives the renderer its fonts (DocumentPages), so a figure's text is laid out and drawn.
  const std::string fonts = PP_BROWSER_ASSETS_DIR "/fonts/";
  lunasvg_add_font_face_from_file(pp::dude::view::kFigureFamily, false, false, (fonts + "Inter-Regular.ttf").c_str());
  lunasvg_add_font_face_from_file(pp::dude::view::kFigureFamily, true, false, (fonts + "Inter-Bold.ttf").c_str());
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string_view svg(reinterpret_cast<const char*>(data), size);
  const auto figure = pp::dude::present::ReadSvgFigure(svg);
  if (!figure) {
    return 0;
  }
  pp::dude::present::fuzz::CheckFigure(*figure);
  const std::string markup = pp::dude::view::FigureMarkup(pp::dude::present::fuzz::ViewFigure(*figure));
  const auto document = lunasvg::Document::loadFromData(markup);
  if (document) {
    const int width = std::max(1, figure->width / 4);
    const int height = std::max(1, figure->height / 4);
    (void)document->renderToBitmap(width, height);
  }
  return 0;
}
