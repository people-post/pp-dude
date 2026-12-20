#pragma once

#include "present/document/DocumentBlocks.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace pp::dude::present {

/** An inline `svg` longer than this is not drawn (projects/in-app-reader IR005, IR010). */
inline constexpr size_t kSvgFigureMaxBytes = 1024 * 1024;
/** The most elements the reader reads in one `svg`; a larger one is not drawn. */
inline constexpr size_t kSvgFigureMaxReadElements = 8192;
/** The most nodes a figure keeps (`use` copies counted); the rest are left out. */
inline constexpr size_t kSvgFigureMaxNodes = 2048;
/** How deep a figure's elements go; deeper ones are left out. */
inline constexpr size_t kSvgFigureMaxDepth = 32;
/** The most bytes of text a figure keeps. */
inline constexpr size_t kSvgFigureMaxTextBytes = 8 * 1024;
/** The most path segments and points a figure keeps; a path or shape past them is left out. */
inline constexpr size_t kSvgFigureMaxSegments = 32 * 1024;
/** The most dashes a figure draws; a line that would pass it is drawn solid. */
inline constexpr size_t kSvgFigureMaxDashes = 64 * 1024;
/** The most marker and pattern elements a figure draws, each time one is drawn counted; past them, none. */
inline constexpr size_t kSvgFigureMaxPaintedNodes = 16 * 1024;
/** The longest side a figure is drawn at, in dp: a larger one is drawn smaller, its shape kept. */
inline constexpr int kSvgFigureMaxSide = 960;
/** A figure smaller than this on both sides is an icon, not a figure: it is left out, as before IR010. */
inline constexpr int kSvgFigureMinSide = 48;

/**
 * An inline `svg` (its start tag to its end tag) read through the figure allowlist (projects/in-app-reader IR010), or
 * nothing when it is no figure (too small, too large, nothing drawn).
 *
 * Kept: `g`, `defs`, `path`, `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `text`, `tspan`, gradients
 * and their `stop`s, `marker`, `pattern`; their geometry, paint, stroke, opacity, transform and text attributes, each
 * value read and written again (numbers, path data, transforms, colours). `use` is drawn by copying the `symbol` or
 * element it names in its place (never another file's); `a` is a group. Everything else is left out with its content:
 * `style`, `script`, `image`, `foreignObject`, animation, clips, masks, filters, `href`s, `class`, `style` and
 * `font-family` attributes, and any `url()` but a reference to the figure's own `#id`. Text is drawn in the app's
 * fonts (the view names them).
 *
 * Bounds, so a hostile figure costs no more than a large one: the counts above; every point and length kept within
 * eight times the figure's size around it (through the transforms); a marker no larger than the figure, a pattern's
 * tile no larger than a quarter of it; no more than four layers of group opacity.
 */
std::optional<DocumentFigure> ReadSvgFigure(std::string_view svg);

/** The words of a figure's text, in order, split by spaces: what the page says where it cannot draw it. */
std::string FigureWords(const DocumentFigure& figure);

} // namespace pp::dude::present
