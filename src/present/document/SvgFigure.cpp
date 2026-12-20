#include "present/document/SvgFigure.h"

#include "present/document/HtmlText.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

// ---------------------------------------------------------------------------------------------------------------------
// Elements and attributes the figure keeps

enum class Element : uint8_t {
  Svg,
  G,
  Defs,
  Symbol,
  Use,
  Path,
  Rect,
  Circle,
  Ellipse,
  Line,
  Polyline,
  Polygon,
  Text,
  Tspan,
  LinearGradient,
  RadialGradient,
  Stop,
  Marker,
  Pattern,
  Count,
};

struct ElementName {
  std::string_view lower; ///< as an HTML page may write it
  std::string_view name;  ///< as the figure writes it
  Element element;
};

constexpr std::array kElementNames = {
    ElementName{"svg", "svg", Element::Svg},
    ElementName{"g", "g", Element::G},
    ElementName{"a", "g", Element::G}, // a link draws its content; the link itself is left out
    ElementName{"defs", "defs", Element::Defs},
    ElementName{"symbol", "symbol", Element::Symbol},
    ElementName{"use", "use", Element::Use},
    ElementName{"path", "path", Element::Path},
    ElementName{"rect", "rect", Element::Rect},
    ElementName{"circle", "circle", Element::Circle},
    ElementName{"ellipse", "ellipse", Element::Ellipse},
    ElementName{"line", "line", Element::Line},
    ElementName{"polyline", "polyline", Element::Polyline},
    ElementName{"polygon", "polygon", Element::Polygon},
    ElementName{"text", "text", Element::Text},
    ElementName{"tspan", "tspan", Element::Tspan},
    ElementName{"lineargradient", "linearGradient", Element::LinearGradient},
    ElementName{"radialgradient", "radialGradient", Element::RadialGradient},
    ElementName{"stop", "stop", Element::Stop},
    ElementName{"marker", "marker", Element::Marker},
    ElementName{"pattern", "pattern", Element::Pattern},
};

std::string_view NameOf(const Element element) {
  for (const ElementName& known : kElementNames) {
    if (known.element == element) {
      return known.name;
    }
  }
  return {};
}

constexpr uint32_t Bit(const Element element) {
  return uint32_t{1} << static_cast<uint32_t>(element);
}

constexpr uint32_t kShapes = Bit(Element::Path) | Bit(Element::Rect) | Bit(Element::Circle) | Bit(Element::Ellipse) |
                             Bit(Element::Line) | Bit(Element::Polyline) | Bit(Element::Polygon);
constexpr uint32_t kTexts = Bit(Element::Text) | Bit(Element::Tspan);
constexpr uint32_t kGradients = Bit(Element::LinearGradient) | Bit(Element::RadialGradient);
/** Where paint, stroke, opacity and text attributes are kept: everything drawn, and what holds what is drawn. */
constexpr uint32_t kPainted = kShapes | kTexts | Bit(Element::G) | Bit(Element::Svg) | Bit(Element::Use) |
                              Bit(Element::Symbol) | Bit(Element::Marker) | Bit(Element::Pattern);
/** Markers are drawn at the ends of these. */
constexpr uint32_t kMarkable = Bit(Element::Path) | Bit(Element::Line) | Bit(Element::Polyline) | Bit(Element::Polygon);

enum class Kind : uint8_t {
  Length,      ///< a number, "px" or "%"
  Lengths,     ///< a text's x, y, dx, dy: lengths split by spaces or commas
  Points,      ///< a polyline's or polygon's points
  PathData,    ///< a path's d
  Transform,   ///< a transform list
  ViewBox,     ///< four numbers
  AspectRatio, ///< preserveAspectRatio
  Paint,       ///< a colour, none, or url(#id) of a gradient or pattern with a colour after it
  Color,       ///< a colour (a stop's)
  MarkerRef,   ///< url(#id) of a marker, or none
  Href,        ///< #id: read by `use`, never written
  Fraction,    ///< 0 to 1, or a percentage
  Keyword,     ///< one of `keywords`
  Angle,       ///< a marker's orient: auto, auto-start-reverse or an angle
  Dashes,      ///< stroke-dasharray
};

struct AttributeName {
  std::string_view lower;
  std::string_view name;
  Kind kind;
  uint32_t elements;         ///< where it is kept
  std::string_view keywords; ///< Kind::Keyword: "|a|b|c|"
  bool inherited = false;    ///< presentation attributes a child takes from its parent
};

constexpr std::array kAttributeNames = {
    AttributeName{"x", "x", Kind::Length, Bit(Element::Rect) | Bit(Element::Use) | Bit(Element::Pattern)},
    AttributeName{"y", "y", Kind::Length, Bit(Element::Rect) | Bit(Element::Use) | Bit(Element::Pattern)},
    AttributeName{"width", "width", Kind::Length,
                  Bit(Element::Rect) | Bit(Element::Use) | Bit(Element::Pattern) | Bit(Element::Svg)},
    AttributeName{"height", "height", Kind::Length,
                  Bit(Element::Rect) | Bit(Element::Use) | Bit(Element::Pattern) | Bit(Element::Svg)},
    AttributeName{"rx", "rx", Kind::Length, Bit(Element::Rect) | Bit(Element::Ellipse)},
    AttributeName{"ry", "ry", Kind::Length, Bit(Element::Rect) | Bit(Element::Ellipse)},
    AttributeName{"cx", "cx", Kind::Length, Bit(Element::Circle) | Bit(Element::Ellipse) | kGradients},
    AttributeName{"cy", "cy", Kind::Length, Bit(Element::Circle) | Bit(Element::Ellipse) | kGradients},
    AttributeName{"r", "r", Kind::Length, Bit(Element::Circle) | kGradients},
    AttributeName{"fx", "fx", Kind::Length, Bit(Element::RadialGradient)},
    AttributeName{"fy", "fy", Kind::Length, Bit(Element::RadialGradient)},
    AttributeName{"x1", "x1", Kind::Length, Bit(Element::Line) | kGradients},
    AttributeName{"y1", "y1", Kind::Length, Bit(Element::Line) | kGradients},
    AttributeName{"x2", "x2", Kind::Length, Bit(Element::Line) | kGradients},
    AttributeName{"y2", "y2", Kind::Length, Bit(Element::Line) | kGradients},
    AttributeName{"d", "d", Kind::PathData, Bit(Element::Path)},
    AttributeName{"points", "points", Kind::Points, Bit(Element::Polyline) | Bit(Element::Polygon)},
    AttributeName{"dx", "dx", Kind::Lengths, kTexts},
    AttributeName{"dy", "dy", Kind::Lengths, kTexts},
    AttributeName{"transform", "transform", Kind::Transform, kShapes | kTexts | Bit(Element::G) | Bit(Element::Use)},
    AttributeName{"gradienttransform", "gradientTransform", Kind::Transform, kGradients},
    AttributeName{"patterntransform", "patternTransform", Kind::Transform, Bit(Element::Pattern)},
    AttributeName{"viewbox", "viewBox", Kind::ViewBox,
                  Bit(Element::Svg) | Bit(Element::Symbol) | Bit(Element::Marker) | Bit(Element::Pattern)},
    AttributeName{"preserveaspectratio", "preserveAspectRatio", Kind::AspectRatio,
                  Bit(Element::Svg) | Bit(Element::Symbol) | Bit(Element::Marker) | Bit(Element::Pattern)},
    AttributeName{"href", "href", Kind::Href, Bit(Element::Use)},
    AttributeName{"xlink:href", "href", Kind::Href, Bit(Element::Use)},
    AttributeName{"id", "id", Kind::Href,
                  kGradients | Bit(Element::Marker) | Bit(Element::Pattern) | Bit(Element::Symbol) | kShapes | kTexts |
                      Bit(Element::G)},
    AttributeName{"gradientunits", "gradientUnits", Kind::Keyword, kGradients, "|userSpaceOnUse|objectBoundingBox|"},
    AttributeName{"spreadmethod", "spreadMethod", Kind::Keyword, kGradients, "|pad|reflect|repeat|"},
    AttributeName{"offset", "offset", Kind::Fraction, Bit(Element::Stop)},
    AttributeName{"stop-color", "stop-color", Kind::Color, Bit(Element::Stop)},
    AttributeName{"stop-opacity", "stop-opacity", Kind::Fraction, Bit(Element::Stop)},
    AttributeName{"refx", "refX", Kind::Length, Bit(Element::Marker)},
    AttributeName{"refy", "refY", Kind::Length, Bit(Element::Marker)},
    AttributeName{"markerwidth", "markerWidth", Kind::Length, Bit(Element::Marker)},
    AttributeName{"markerheight", "markerHeight", Kind::Length, Bit(Element::Marker)},
    AttributeName{"markerunits", "markerUnits", Kind::Keyword, Bit(Element::Marker), "|strokeWidth|userSpaceOnUse|"},
    AttributeName{"orient", "orient", Kind::Angle, Bit(Element::Marker)},
    AttributeName{"patternunits", "patternUnits", Kind::Keyword, Bit(Element::Pattern), "|userSpaceOnUse|"},
    AttributeName{"patterncontentunits", "patternContentUnits", Kind::Keyword, Bit(Element::Pattern),
                  "|userSpaceOnUse|"},
    // Presentation attributes: kept where something is drawn, taken by children.
    AttributeName{"fill", "fill", Kind::Paint, kPainted, {}, true},
    AttributeName{"stroke", "stroke", Kind::Paint, kPainted, {}, true},
    AttributeName{"color", "color", Kind::Color, kPainted, {}, true},
    AttributeName{"opacity", "opacity", Kind::Fraction, kPainted, {}, false},
    AttributeName{"fill-opacity", "fill-opacity", Kind::Fraction, kPainted, {}, true},
    AttributeName{"stroke-opacity", "stroke-opacity", Kind::Fraction, kPainted, {}, true},
    AttributeName{"stroke-width", "stroke-width", Kind::Length, kPainted, {}, true},
    AttributeName{"stroke-dasharray", "stroke-dasharray", Kind::Dashes, kPainted, {}, true},
    AttributeName{"stroke-dashoffset", "stroke-dashoffset", Kind::Length, kPainted, {}, true},
    AttributeName{"stroke-linecap", "stroke-linecap", Kind::Keyword, kPainted, "|butt|round|square|", true},
    AttributeName{"stroke-linejoin", "stroke-linejoin", Kind::Keyword, kPainted, "|miter|round|bevel|", true},
    AttributeName{"stroke-miterlimit", "stroke-miterlimit", Kind::Length, kPainted, {}, true},
    AttributeName{"fill-rule", "fill-rule", Kind::Keyword, kPainted, "|nonzero|evenodd|", true},
    AttributeName{"marker-start", "marker-start", Kind::MarkerRef, kPainted, {}, true},
    AttributeName{"marker-end", "marker-end", Kind::MarkerRef, kPainted, {}, true},
    AttributeName{"visibility", "visibility", Kind::Keyword, kPainted, "|visible|hidden|collapse|", true},
    AttributeName{"display", "display", Kind::Keyword, kPainted, "|inline|none|", false},
    AttributeName{"font-size", "font-size", Kind::Length, kPainted, {}, true},
    AttributeName{"font-weight", "font-weight", Kind::Keyword, kPainted,
                  "|normal|bold|bolder|lighter|100|200|300|400|500|600|700|800|900|", true},
    AttributeName{"font-style", "font-style", Kind::Keyword, kPainted, "|normal|italic|oblique|", true},
    AttributeName{"text-anchor", "text-anchor", Kind::Keyword, kPainted, "|start|middle|end|", true},
    AttributeName{"dominant-baseline", "dominant-baseline", Kind::Keyword, kPainted,
                  "|auto|middle|central|hanging|alphabetic|ideographic|mathematical|text-before-edge|"
                  "text-after-edge|text-top|text-bottom|",
                  true},
    AttributeName{"alignment-baseline", "alignment-baseline", Kind::Keyword, kTexts,
                  "|auto|baseline|middle|central|hanging|alphabetic|ideographic|mathematical|before-edge|"
                  "after-edge|text-before-edge|text-after-edge|",
                  false},
};

/** A text's x and y are lists; elsewhere one length. */
Kind KindOn(const AttributeName& attribute, const Element element) {
  if (attribute.kind == Kind::Length && (attribute.name == "x" || attribute.name == "y") &&
      (element == Element::Text || element == Element::Tspan)) {
    return Kind::Lengths;
  }
  return attribute.kind;
}

bool KeptOn(const AttributeName& attribute, const Element element) {
  if ((attribute.name == "x" || attribute.name == "y") && (element == Element::Text || element == Element::Tspan)) {
    return true;
  }
  return (attribute.elements & Bit(element)) != 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// Characters and numbers

bool IsXmlSpace(const char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

char Lower(const char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool IsDigit(const char c) {
  return c >= '0' && c <= '9';
}

bool IsNameChar(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || IsDigit(c) || c == '-' || c == '_' || c == ':' || c == '.';
}

std::string_view Trimmed(std::string_view s) {
  while (!s.empty() && IsXmlSpace(s.front())) {
    s.remove_prefix(1);
  }
  while (!s.empty() && IsXmlSpace(s.back())) {
    s.remove_suffix(1);
  }
  return s;
}

void SkipSpaces(std::string_view& in) {
  while (!in.empty() && IsXmlSpace(in.front())) {
    in.remove_prefix(1);
  }
}

/** Spaces, then at most one comma and the spaces after it. */
void SkipSeparator(std::string_view& in) {
  SkipSpaces(in);
  if (!in.empty() && in.front() == ',') {
    in.remove_prefix(1);
    SkipSpaces(in);
  }
}

/** The largest number the figure keeps anywhere; past it a value is no figure's. */
constexpr double kLargestNumber = 1e7;

/**
 * A number at the start of `in` as SVG writes them (sign, digits, a point and digits, an exponent), `in` then past it.
 * Read digit by digit: the locale never changes it. False, `in` unchanged, when there is none or it is too large.
 */
bool ReadNumber(std::string_view& in, double& out) {
  std::string_view s = in;
  bool negative = false;
  if (!s.empty() && (s.front() == '+' || s.front() == '-')) {
    negative = s.front() == '-';
    s.remove_prefix(1);
  }
  double value = 0;
  bool digits = false;
  int scale = 0;
  while (!s.empty() && IsDigit(s.front())) {
    if (value < 1e17) {
      value = value * 10 + (s.front() - '0');
    } else {
      ++scale; // digits past what a double holds still count as places
    }
    digits = true;
    s.remove_prefix(1);
  }
  if (!s.empty() && s.front() == '.') {
    s.remove_prefix(1);
    while (!s.empty() && IsDigit(s.front())) {
      if (value < 1e17) {
        value = value * 10 + (s.front() - '0');
        --scale;
      }
      digits = true;
      s.remove_prefix(1);
    }
  }
  if (!digits) {
    return false;
  }
  if (s.size() >= 2 && (s.front() == 'e' || s.front() == 'E') &&
      (IsDigit(s[1]) || ((s[1] == '+' || s[1] == '-') && s.size() >= 3 && IsDigit(s[2])))) {
    s.remove_prefix(1); // an "e" followed by no digits ("1em") is a unit, not an exponent
    bool exponent_negative = false;
    if (s.front() == '+' || s.front() == '-') {
      exponent_negative = s.front() == '-';
      s.remove_prefix(1);
    }
    int exponent = 0;
    while (!s.empty() && IsDigit(s.front())) {
      exponent = std::min(exponent * 10 + (s.front() - '0'), 1000);
      s.remove_prefix(1);
    }
    scale += exponent_negative ? -exponent : exponent;
  }
  scale = std::clamp(scale, -400, 400);
  const double result = value == 0 ? 0 : value * std::pow(10.0, scale);
  if (!std::isfinite(result) || result > kLargestNumber) {
    return false;
  }
  out = negative ? -result : result;
  in = s;
  return true;
}

/** `value` written back: up to seven significant digits, no exponent, "." for the point whatever the locale. */
std::string FormatNumber(double value) {
  if (!std::isfinite(value) || std::fabs(value) < 1e-7) {
    return "0";
  }
  std::string out;
  if (value < 0) {
    out.push_back('-');
    value = -value;
  }
  int exponent = static_cast<int>(std::floor(std::log10(value)));
  auto digits = static_cast<long long>(std::llround(value * std::pow(10.0, 6 - exponent)));
  if (digits >= 10'000'000) { // rounded up a place
    ++exponent;
    digits = std::llround(value * std::pow(10.0, 6 - exponent));
  }
  std::string seven = std::to_string(digits);
  if (exponent >= 6) {
    out += seven;
    out.append(static_cast<size_t>(exponent - 6), '0');
    return out;
  }
  std::string whole;
  std::string fraction;
  if (exponent < 0) {
    whole = "0";
    fraction = std::string(static_cast<size_t>(-exponent - 1), '0') + seven;
  } else {
    whole = seven.substr(0, static_cast<size_t>(exponent) + 1);
    fraction = seven.substr(static_cast<size_t>(exponent) + 1);
  }
  while (!fraction.empty() && fraction.back() == '0') {
    fraction.pop_back();
  }
  out += whole;
  if (!fraction.empty()) {
    out += "." + fraction;
  }
  return out == "-0" ? "0" : out;
}

/** A length: a number, then "px", "%" or nothing, then nothing but spaces. */
bool ReadLength(std::string_view value, double& out, bool& percent) {
  value = Trimmed(value);
  if (!ReadNumber(value, out)) {
    return false;
  }
  percent = false;
  if (value == "%") {
    percent = true;
    return true;
  }
  return value.empty() || value == "px";
}

/** Numbers split by spaces or a comma, at most `most`; false when anything else is there. */
bool ReadNumbers(std::string_view value, std::vector<double>& out, const size_t most) {
  out.clear();
  value = Trimmed(value);
  while (!value.empty()) {
    double number = 0;
    if (out.size() >= most || !ReadNumber(value, number)) {
      return false;
    }
    if (value.substr(0, 2) == "px") {
      value.remove_prefix(2);
    }
    out.push_back(number);
    SkipSeparator(value);
  }
  return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// Geometry

/** An affine map (SVG's matrix(a b c d e f)): x' = a x + c y + e, y' = b x + d y + f. */
struct Matrix {
  double a = 1;
  double b = 0;
  double c = 0;
  double d = 1;
  double e = 0;
  double f = 0;
};

/** `outer` after `inner`: a point mapped by `inner`, then by `outer`. */
Matrix Times(const Matrix& outer, const Matrix& inner) {
  return {outer.a * inner.a + outer.c * inner.b,           outer.b * inner.a + outer.d * inner.b,
          outer.a * inner.c + outer.c * inner.d,           outer.b * inner.c + outer.d * inner.d,
          outer.a * inner.e + outer.c * inner.f + outer.e, outer.b * inner.e + outer.d * inner.f + outer.f};
}

/** At least how much it stretches any length (its Frobenius norm). */
double Stretch(const Matrix& m) {
  return std::sqrt(m.a * m.a + m.b * m.b + m.c * m.c + m.d * m.d);
}

std::string MatrixText(const Matrix& m) {
  return "matrix(" + FormatNumber(m.a) + " " + FormatNumber(m.b) + " " + FormatNumber(m.c) + " " + FormatNumber(m.d) +
         " " + FormatNumber(m.e) + " " + FormatNumber(m.f) + ")";
}

constexpr double kPi = 3.14159265358979323846;

/** A transform list (matrix, translate, scale, rotate, skewX, skewY) as one matrix; false when it is not one. */
bool ReadTransform(std::string_view value, Matrix& out) {
  out = {};
  value = Trimmed(value);
  int functions = 0;
  while (!value.empty()) {
    if (++functions > 32) {
      return false;
    }
    size_t name_end = 0;
    while (name_end < value.size() &&
           ((value[name_end] >= 'a' && value[name_end] <= 'z') || (value[name_end] >= 'A' && value[name_end] <= 'Z'))) {
      ++name_end;
    }
    const std::string_view name = value.substr(0, name_end);
    value.remove_prefix(name_end);
    SkipSpaces(value);
    if (value.empty() || value.front() != '(') {
      return false;
    }
    const size_t close = value.find(')');
    if (close == std::string_view::npos) {
      return false;
    }
    std::vector<double> n;
    if (!ReadNumbers(value.substr(1, close - 1), n, 6)) {
      return false;
    }
    value.remove_prefix(close + 1);
    SkipSeparator(value);
    Matrix step;
    if (name == "matrix" && n.size() == 6) {
      step = {n[0], n[1], n[2], n[3], n[4], n[5]};
    } else if (name == "translate" && (n.size() == 1 || n.size() == 2)) {
      step.e = n[0];
      step.f = n.size() == 2 ? n[1] : 0;
    } else if (name == "scale" && (n.size() == 1 || n.size() == 2)) {
      step.a = n[0];
      step.d = n.size() == 2 ? n[1] : n[0];
    } else if (name == "rotate" && (n.size() == 1 || n.size() == 3)) {
      const double angle = n[0] * kPi / 180;
      const double cos = std::cos(angle);
      const double sin = std::sin(angle);
      step = {cos, sin, -sin, cos, 0, 0};
      if (n.size() == 3) { // about (cx, cy)
        step = Times(Times(Matrix{1, 0, 0, 1, n[1], n[2]}, step), Matrix{1, 0, 0, 1, -n[1], -n[2]});
      }
    } else if ((name == "skewX" || name == "skewY") && n.size() == 1 && std::fabs(n[0]) <= 85) {
      const double tan = std::tan(n[0] * kPi / 180);
      (name == "skewX" ? step.c : step.b) = tan;
    } else {
      return false;
    }
    out = Times(out, step);
  }
  const double stretch = Stretch(out);
  return std::isfinite(stretch) && std::isfinite(out.e) && std::isfinite(out.f) && stretch <= 1e6 && stretch >= 1e-6 &&
         std::fabs(out.e) <= kLargestNumber && std::fabs(out.f) <= kLargestNumber;
}

struct Box {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
};

bool ReadViewBox(const std::string_view value, Box& out) {
  std::vector<double> n;
  if (!ReadNumbers(value, n, 4) || n.size() != 4 || n[2] <= 0 || n[3] <= 0) {
    return false;
  }
  out = {n[0], n[1], n[2], n[3]};
  return true;
}

/** preserveAspectRatio: "none", or an alignment and "meet" or "slice"; written back as read. */
bool ReadAspectRatio(std::string_view value, std::string& out) {
  value = Trimmed(value);
  const size_t space = value.find_first_of(" \t\n\r\f");
  const std::string_view align = value.substr(0, space);
  const std::string_view rest = space == std::string_view::npos ? std::string_view{} : Trimmed(value.substr(space));
  bool known = align == "none";
  for (const std::string_view x : {"xMin", "xMid", "xMax"}) {
    for (const std::string_view y : {"YMin", "YMid", "YMax"}) {
      known = known || (align.size() == 8 && align.substr(0, 4) == x && align.substr(4) == y);
    }
  }
  if (!known || !(rest.empty() || rest == "meet" || rest == "slice")) {
    return false;
  }
  out = std::string(align);
  if (!rest.empty()) {
    out += " " + std::string(rest);
  }
  return true;
}

/** The map from a view box into a `width` by `height` area, as `aspect` (preserveAspectRatio) says. */
Matrix FitViewBox(const Box& box, const double width, const double height, const std::string& aspect) {
  double sx = width / box.width;
  double sy = height / box.height;
  if (aspect.substr(0, 4) == "none") {
    return {sx, 0, 0, sy, -box.x * sx, -box.y * sy};
  }
  const bool slice = aspect.find("slice") != std::string::npos;
  const double s = slice ? std::max(sx, sy) : std::min(sx, sy);
  const std::string_view x = aspect.size() >= 8 ? std::string_view(aspect).substr(1, 3) : "Mid";
  const std::string_view y = aspect.size() >= 8 ? std::string_view(aspect).substr(5, 3) : "Mid";
  double tx = -box.x * s;
  double ty = -box.y * s;
  const double spare_x = width - box.width * s;
  const double spare_y = height - box.height * s;
  tx += x == "Min" ? 0 : x == "Mid" ? spare_x / 2 : spare_x;
  ty += y == "Min" ? 0 : y == "Mid" ? spare_y / 2 : spare_y;
  return {s, 0, 0, s, tx, ty};
}

/**
 * The space a figure's points are measured in: its own (the root's view box), or a marker's or a pattern's. A point
 * may be up to `reach` from `centre_x`, `centre_y` on either axis: eight times the space's larger side.
 */
struct Space {
  double centre_x = 0;
  double centre_y = 0;
  double size = 1;
  double reach = 8;
};

Space SpaceOf(const Box& box) {
  const double size = std::max(box.width, box.height);
  return {box.x + box.width / 2, box.y + box.height / 2, size, 8 * size};
}

bool PointFits(const Matrix& m, const Space& space, const double x, const double y) {
  const double mapped_x = m.a * x + m.c * y + m.e;
  const double mapped_y = m.b * x + m.d * y + m.f;
  return std::isfinite(mapped_x) && std::isfinite(mapped_y) && std::fabs(mapped_x - space.centre_x) <= space.reach &&
         std::fabs(mapped_y - space.centre_y) <= space.reach;
}

/** Any coordinate or length `value` in the element's own units stays within reach, wherever the other one is. */
bool ScalarFits(const Matrix& m, const Space& space, const double value) {
  const double origin = std::max(std::fabs(m.e - space.centre_x), std::fabs(m.f - space.centre_y));
  const double far = origin + Stretch(m) * std::sqrt(2.0) * std::fabs(value);
  return std::isfinite(far) && far <= space.reach;
}

/**
 * Path data read and written again (one command letter per segment, numbers as FormatNumber writes them), every point
 * within reach; `length` is at least the path's length, in its own units (control polygons; an arc as a half turn).
 */
struct PathRead {
  std::string text;
  size_t segments = 0;
  double length = 0;
};

int ArgumentsOf(const char command) {
  switch (Lower(command)) {
    case 'm':
    case 'l':
    case 't':
      return 2;
    case 'h':
    case 'v':
      return 1;
    case 'c':
      return 6;
    case 's':
    case 'q':
      return 4;
    case 'a':
      return 7;
    case 'z':
      return 0;
    default:
      return -1;
  }
}

/** An arc's flag: a single 0 or 1, which may run into the next number ("a4,4 0 01 8,0"). */
bool ReadFlag(std::string_view& in, double& out) {
  SkipSeparator(in);
  if (in.empty() || (in.front() != '0' && in.front() != '1')) {
    return false;
  }
  out = in.front() == '1' ? 1 : 0;
  in.remove_prefix(1);
  return true;
}

/** False when a point is out of reach or the segments run out; what was read before the first error is kept. */
bool ReadPath(std::string_view in, const Matrix& m, const Space& space, const size_t segments_left, PathRead& out) {
  double x = 0;
  double y = 0;
  double start_x = 0;
  double start_y = 0;
  // The last curve's control point the next shorthand reflects (S after C or S, T after Q or T): it is drawn as any
  // other, so it is checked and measured as one.
  double control_x = 0;
  double control_y = 0;
  char control_of = 0; // 'c' a cubic's, 'q' a quadratic's, 0 none
  char command = 0;
  bool first = true;
  while (true) {
    SkipSeparator(in);
    if (in.empty()) {
      return true;
    }
    if (ArgumentsOf(in.front()) >= 0 && !IsDigit(in.front())) {
      command = in.front();
      in.remove_prefix(1);
    } else if (command == 0 || Lower(command) == 'z') {
      return true; // numbers with no command: the rest is an error, drawn up to here
    } else if (Lower(command) == 'm') {
      command = command == 'm' ? 'l' : 'L'; // a moveto's later pairs are linetos
    }
    if (first && Lower(command) != 'm') {
      return true;
    }
    first = false;
    if (++out.segments > segments_left) {
      return false;
    }
    const int count = ArgumentsOf(command);
    std::array<double, 7> n{};
    for (int k = 0; k < count; ++k) {
      SkipSeparator(in);
      const bool flag = Lower(command) == 'a' && (k == 3 || k == 4);
      if (!(flag ? ReadFlag(in, n[static_cast<size_t>(k)]) : ReadNumber(in, n[static_cast<size_t>(k)]))) {
        --out.segments;
        return true; // drawn up to the segment before
      }
    }
    const bool relative = command >= 'a' && command <= 'z';
    const double base_x = relative ? x : 0;
    const double base_y = relative ? y : 0;
    std::array<double, 6> points{}; // up to three absolute points
    int point_count = 0;
    double end_x = x;
    double end_y = y;
    switch (Lower(command)) {
      case 'z':
        end_x = start_x;
        end_y = start_y;
        break;
      case 'h':
        end_x = base_x + n[0];
        break;
      case 'v':
        end_y = base_y + n[0];
        break;
      case 'a':
        if (!ScalarFits(m, space, n[0]) || !ScalarFits(m, space, n[1])) {
          return false;
        }
        end_x = base_x + n[5];
        end_y = base_y + n[6];
        break;
      default:
        point_count = count / 2;
        for (int k = 0; k < point_count; ++k) {
          points[static_cast<size_t>(2 * k)] = base_x + n[static_cast<size_t>(2 * k)];
          points[static_cast<size_t>(2 * k + 1)] = base_y + n[static_cast<size_t>(2 * k + 1)];
        }
        end_x = points[static_cast<size_t>(2 * point_count - 2)];
        end_y = points[static_cast<size_t>(2 * point_count - 1)];
        break;
    }
    if (point_count == 0) {
      points[0] = end_x;
      points[1] = end_y;
      point_count = 1;
    }
    double from_x = x;
    double from_y = y;
    for (int k = 0; k < point_count; ++k) {
      const double px = points[static_cast<size_t>(2 * k)];
      const double py = points[static_cast<size_t>(2 * k + 1)];
      if (!PointFits(m, space, px, py)) {
        return false;
      }
      if (Lower(command) != 'm') {
        out.length += std::hypot(px - from_x, py - from_y);
      }
      from_x = px;
      from_y = py;
    }
    const char lower = Lower(command);
    if (lower == 's' || lower == 't') {
      const bool reflects = control_of == (lower == 's' ? 'c' : 'q');
      const double reflected_x = reflects ? 2 * x - control_x : x;
      const double reflected_y = reflects ? 2 * y - control_y : y;
      if (!PointFits(m, space, reflected_x, reflected_y)) {
        return false;
      }
      out.length += 2 * std::hypot(reflected_x - x, reflected_y - y);
      control_x = lower == 's' ? points[0] : reflected_x;
      control_y = lower == 's' ? points[1] : reflected_y;
      control_of = lower == 's' ? 'c' : 'q';
    } else if (lower == 'c' || lower == 'q') {
      control_x = points[lower == 'c' ? 2 : 0];
      control_y = points[lower == 'c' ? 3 : 1];
      control_of = lower;
    } else {
      control_of = 0;
    }
    if (lower == 'a') {
      // Up to a whole ellipse (a large arc), or half a circle over the chord when the radii are too small for it.
      out.length += 2 * kPi * std::max({std::fabs(n[0]), std::fabs(n[1]), std::hypot(end_x - x, end_y - y)});
    }
    out.text.push_back(command);
    for (int k = 0; k < count; ++k) {
      out.text.push_back(k == 0 ? ' ' : ',');
      out.text += FormatNumber(n[static_cast<size_t>(k)]);
    }
    out.text.push_back(' ');
    x = end_x;
    y = end_y;
    if (Lower(command) == 'm') {
      start_x = x;
      start_y = y;
    }
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// Colours

bool IsHex(const char c) {
  return IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/** A colour: #rgb, #rgba, #rrggbb, #rrggbbaa, rgb()/rgba() of numbers, a colour name, currentColor or transparent. */
bool ReadColor(std::string_view value, std::string& out) {
  value = Trimmed(value);
  if (!value.empty() && value.front() == '#') {
    const std::string_view hex = value.substr(1);
    if ((hex.size() == 3 || hex.size() == 4 || hex.size() == 6 || hex.size() == 8) &&
        std::all_of(hex.begin(), hex.end(), IsHex)) {
      out = std::string(value);
      return true;
    }
    return false;
  }
  std::string lower;
  for (const char c : value.substr(0, 32)) {
    lower.push_back(Lower(c));
  }
  if (lower.substr(0, 4) == "rgb(" || lower.substr(0, 5) == "rgba(") {
    const size_t open = value.find('(');
    if (value.back() != ')') {
      return false;
    }
    std::string_view inner = value.substr(open + 1, value.size() - open - 2);
    std::vector<std::string> parts;
    while (true) {
      SkipSeparator(inner);
      if (inner.empty()) {
        break;
      }
      double number = 0;
      if (parts.size() >= 4 || !ReadNumber(inner, number)) {
        return false;
      }
      std::string part = FormatNumber(number);
      if (!inner.empty() && inner.front() == '%') {
        part.push_back('%');
        inner.remove_prefix(1);
      }
      parts.push_back(std::move(part));
    }
    if (parts.size() < 3) {
      return false;
    }
    out = parts.size() == 4 ? "rgba(" : "rgb(";
    for (size_t k = 0; k < parts.size(); ++k) {
      out += (k == 0 ? "" : ",") + parts[k];
    }
    out += ")";
    return true;
  }
  if (lower == "currentcolor") {
    out = "currentColor";
    return true;
  }
  if (value.size() >= 3 && value.size() <= 24 &&
      std::all_of(lower.begin(), lower.end(), [](const char c) { return c >= 'a' && c <= 'z'; })) {
    out = lower; // a colour name; one the renderer does not know draws as none
    return true;
  }
  return false;
}

/** "url(#id)" and what follows it; false when the value does not start with url(. */
bool ReadUrl(std::string_view value, std::string& id, std::string_view& rest) {
  value = Trimmed(value);
  if (value.size() < 5 || Lower(value[0]) != 'u' || Lower(value[1]) != 'r' || Lower(value[2]) != 'l' ||
      value[3] != '(') {
    return false;
  }
  const size_t close = value.find(')');
  if (close == std::string_view::npos) {
    id.clear();
    rest = {};
    return true;
  }
  std::string_view inner = Trimmed(value.substr(4, close - 4));
  if (inner.size() >= 2 && (inner.front() == '"' || inner.front() == '\'') && inner.back() == inner.front()) {
    inner = inner.substr(1, inner.size() - 2);
  }
  id.clear();
  if (!inner.empty() && inner.front() == '#' && inner.size() <= 65) {
    id = std::string(inner.substr(1)); // any other url (a file, a web address) is never one of the figure's
  }
  rest = Trimmed(value.substr(close + 1));
  return true;
}

/** An id the figure may write: a name's characters, 1 to 64 of them. */
bool IsId(const std::string_view id) {
  return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), IsNameChar);
}

// ---------------------------------------------------------------------------------------------------------------------
// Reading: the svg's allowlisted elements as a tree, nothing else

struct ReadNode {
  Element element = Element::Count; ///< Count: text
  int parent = -1;
  std::vector<int> children;
  std::vector<std::pair<const AttributeName*, std::string>> attributes;
  std::string text;
  std::string id;
};

const ElementName* ElementOf(const std::string_view lower) {
  for (const ElementName& known : kElementNames) {
    if (known.lower == lower) {
      return &known;
    }
  }
  return nullptr;
}

const AttributeName* AttributeOf(const std::string_view lower) {
  for (const AttributeName& known : kAttributeNames) {
    if (known.lower == lower) {
      return &known;
    }
  }
  return nullptr;
}

/** May `child` be kept inside `parent`? */
bool Holds(const Element parent, const Element child) {
  switch (parent) {
    case Element::Text:
    case Element::Tspan:
      return child == Element::Tspan || child == Element::Count;
    case Element::LinearGradient:
    case Element::RadialGradient:
      return child == Element::Stop;
    case Element::Svg:
    case Element::G:
    case Element::Defs:
    case Element::Symbol:
    case Element::Marker:
    case Element::Pattern:
      return child != Element::Svg && child != Element::Stop && child != Element::Tspan && child != Element::Count;
    default:
      return false; // shapes, use and stop hold nothing
  }
}

/** The most open elements followed; a deeper svg is no figure. */
constexpr size_t kReadMaxOpen = 256;
/** The most attributes read on one element. */
constexpr size_t kReadMaxAttributes = 64;

class Reader {
public:
  /** False when the svg is no figure the reader can keep (malformed at its root, too deep, too many elements). */
  bool Read(const std::string_view svg) {
    text_ = svg;
    size_t at = 0;
    while (at < text_.size()) {
      const size_t lt = text_.find('<', at);
      const size_t text_end = lt == std::string_view::npos ? text_.size() : lt;
      if (text_end > at) {
        Text(text_.substr(at, text_end - at), false);
      }
      if (lt == std::string_view::npos) {
        break;
      }
      at = Markup(lt);
      if (failed_) {
        return false;
      }
      if (done_) {
        break;
      }
    }
    return !nodes_.empty() && nodes_.front().element == Element::Svg;
  }

  std::vector<ReadNode> nodes_;

private:
  struct Open {
    std::string lower; ///< its name, for its end tag
    int node = -1;     ///< -1: left out, with all it holds
  };

  size_t Markup(const size_t lt) {
    const std::string_view rest = text_.substr(lt);
    if (rest.substr(0, 4) == "<!--") {
      const size_t end = text_.find("-->", lt + 4);
      return end == std::string_view::npos ? text_.size() : end + 3;
    }
    if (rest.substr(0, 9) == "<![CDATA[") {
      const size_t end = text_.find("]]>", lt + 9);
      const size_t content_end = end == std::string_view::npos ? text_.size() : end;
      Text(text_.substr(lt + 9, content_end - lt - 9), true);
      return end == std::string_view::npos ? text_.size() : end + 3;
    }
    if (rest.substr(0, 2) == "<!" || rest.substr(0, 2) == "<?") {
      const size_t end = text_.find('>', lt + 1);
      return end == std::string_view::npos ? text_.size() : end + 1;
    }
    const bool closing = rest.substr(0, 2) == "</";
    size_t at = lt + (closing ? 2 : 1);
    std::string lower;
    while (at < text_.size() && !IsXmlSpace(text_[at]) && text_[at] != '/' && text_[at] != '>') {
      if (lower.size() < 32) {
        lower.push_back(Lower(text_[at]));
      }
      ++at;
    }
    if (lower.empty()) {
      Text("<", true); // a lone '<' is text
      return lt + 1;
    }
    std::vector<std::pair<std::string, std::string>> attributes;
    bool self_closing = false;
    at = ReadAttributes(at, attributes, self_closing);
    if (closing) {
      End(lower);
    } else {
      Start(lower, attributes, self_closing);
    }
    return at;
  }

  size_t ReadAttributes(size_t at, std::vector<std::pair<std::string, std::string>>& out, bool& self_closing) {
    while (at < text_.size()) {
      const char c = text_[at];
      if (c == '>') {
        return at + 1;
      }
      if (c == '/' || IsXmlSpace(c)) {
        self_closing = c == '/' && at + 1 < text_.size() && text_[at + 1] == '>';
        ++at;
        continue;
      }
      std::string name;
      while (at < text_.size() && !IsXmlSpace(text_[at]) && text_[at] != '/' && text_[at] != '>' && text_[at] != '=') {
        if (name.size() < 32) {
          name.push_back(Lower(text_[at]));
        }
        ++at;
      }
      if (name.empty()) {
        ++at;
        continue;
      }
      while (at < text_.size() && IsXmlSpace(text_[at])) {
        ++at;
      }
      if (at >= text_.size() || text_[at] != '=') {
        continue;
      }
      ++at;
      while (at < text_.size() && IsXmlSpace(text_[at])) {
        ++at;
      }
      size_t value_at = at;
      size_t value_end = at;
      if (at < text_.size() && (text_[at] == '"' || text_[at] == '\'')) {
        const size_t quote = text_.find(text_[at], at + 1);
        value_at = at + 1;
        value_end = quote == std::string_view::npos ? text_.size() : quote;
        at = quote == std::string_view::npos ? text_.size() : quote + 1;
      } else {
        while (at < text_.size() && !IsXmlSpace(text_[at]) && text_[at] != '>') {
          ++at;
        }
        value_end = at;
      }
      if (out.size() < kReadMaxAttributes) {
        out.emplace_back(std::move(name), HtmlDecoded(text_.substr(value_at, value_end - value_at)));
      }
    }
    return text_.size();
  }

  void Start(const std::string& lower, const std::vector<std::pair<std::string, std::string>>& attributes,
             const bool self_closing) {
    if (open_.empty() && !nodes_.empty()) {
      done_ = true; // past the root's end
      return;
    }
    if (open_.size() >= kReadMaxOpen) {
      failed_ = true;
      return;
    }
    const ElementName* known = ElementOf(lower);
    const int parent = open_.empty() ? -1 : open_.back().node;
    const bool kept =
        known != nullptr &&
        (open_.empty() ? known->element == Element::Svg
                       : parent >= 0 && Holds(nodes_[static_cast<size_t>(parent)].element, known->element));
    int node = -1;
    if (kept) {
      if (nodes_.size() >= kSvgFigureMaxReadElements) {
        failed_ = true;
        return;
      }
      node = static_cast<int>(nodes_.size());
      ReadNode read;
      read.element = known->element;
      read.parent = parent;
      for (const auto& [name, value] : attributes) {
        const AttributeName* attribute = AttributeOf(name);
        if (attribute == nullptr || !KeptOn(*attribute, known->element)) {
          continue; // style, class, font-family, events, anything not on the list
        }
        if (attribute->lower == "id") {
          read.id = value;
          continue;
        }
        read.attributes.emplace_back(attribute, value);
      }
      nodes_.push_back(std::move(read));
      if (parent >= 0) {
        nodes_[static_cast<size_t>(parent)].children.push_back(node);
      }
    } else if (open_.empty()) {
      failed_ = true; // no svg at the start
      return;
    }
    if (!self_closing) {
      open_.push_back({lower, node});
    } else if (open_.empty()) {
      done_ = true; // <svg/>
    }
  }

  void End(const std::string& lower) {
    for (size_t k = open_.size(); k > 0; --k) {
      if (open_[k - 1].lower == lower) {
        open_.resize(k - 1);
        done_ = open_.empty();
        return;
      }
    }
  }

  void Text(const std::string_view text, const bool cdata) {
    if (open_.empty() || open_.back().node < 0) {
      return;
    }
    const int parent = open_.back().node;
    const Element element = nodes_[static_cast<size_t>(parent)].element;
    if (element != Element::Text && element != Element::Tspan) {
      return;
    }
    if (nodes_.size() >= kSvgFigureMaxReadElements) {
      failed_ = true;
      return;
    }
    ReadNode node;
    node.parent = parent;
    node.text = cdata ? std::string(text) : HtmlDecoded(text);
    nodes_[static_cast<size_t>(parent)].children.push_back(static_cast<int>(nodes_.size()));
    nodes_.push_back(std::move(node));
  }

  std::string_view text_;
  std::vector<Open> open_;
  bool failed_ = false;
  bool done_ = false;
};

// ---------------------------------------------------------------------------------------------------------------------
// Writing: the read tree, each value checked and written again, `use` copied in, bounds kept

/** What an element passes to what it holds. */
struct State {
  Matrix m;                ///< its units to its space's
  Space space;             ///< the root's, a marker's or a pattern's
  bool in_paint = false;   ///< inside a marker or a pattern: no markers, no patterns
  bool copy = false;       ///< inside a `use` copy
  int layers = 0;          ///< ancestors with an opacity (each a layer the renderer draws apart)
  int uses = 0;            ///< `use`s it is copied through
  int server = -1;         ///< the marker, pattern or gradient being written into the defs
  double font_size = 16;   ///< inherited, in the units where it was set
  double stroke_width = 1; ///< inherited, in the units where it was set
  bool stroked = false;    ///< a stroke paint other than none is inherited
  std::vector<double> dashes;
  std::string marker_start; ///< marker ids inherited
  std::string marker_end;
  std::string fill_pattern; ///< pattern ids inherited
  std::string stroke_pattern;
};

/** What the writer knows of a marker or a pattern once written. */
struct PaintServer {
  Element element = Element::Count;
  size_t nodes = 0;         ///< nodes it draws each time it is drawn
  double size = 0;          ///< a marker's larger side (markerWidth, markerHeight), in its units
  bool stroke_units = true; ///< a marker's markerUnits is strokeWidth
  double tile = 0;          ///< a pattern's larger side times its transform's stretch
};

constexpr int kMaxLayers = 4;
// Opacity layers over the whole figure: each element with an opacity is drawn apart and laid over the rest.
constexpr size_t kMaxLayerCount = 64;
// Dashed lengths over the figure, each in its element's own units: the renderer cuts a curve for its dashes at a fixed
// quarter of a unit there, so a curve far larger in its own units than drawn costs far more than it shows.
constexpr double kMaxDashedLength = 1 << 20;
// The area a figure's glyphs may cover, in figures: a glyph an em square, its em in the figure's units.
constexpr double kMaxGlyphFigures = 16;
constexpr int kMaxUses = 8;
constexpr size_t kMaxStops = 64;
constexpr size_t kMaxListNumbers = 256;
/** The most elements visited, copies counted: `use`s of `use`s that draw nothing still end. */
constexpr size_t kMaxVisits = 64 * 1024;

class Writer {
public:
  Writer(const std::vector<ReadNode>& read, const Space& root_space) : read_(read), root_space_(root_space) {
    for (size_t k = 0; k < read_.size(); ++k) {
      const std::string& id = read_[k].id;
      if (IsId(id)) {
        ids_.try_emplace(id, static_cast<int>(k)); // the first with an id is the one a reference names
      }
    }
  }

  DocumentFigure Write() {
    // Markers, patterns and gradients first, in a defs of their own: drawn things are then checked against them.
    out_.nodes.push_back({"defs", 0, {}, {}});
    const size_t defs = out_.nodes.size();
    for (const bool gradients : {true, false}) { // gradients first: a marker or a pattern may be painted with one
      for (size_t k = 0; k < read_.size(); ++k) {
        const Element element = read_[k].element;
        const bool gradient = element == Element::LinearGradient || element == Element::RadialGradient;
        const bool other = element == Element::Marker || element == Element::Pattern;
        if (gradients ? gradient : other && !InsidePaintServer(static_cast<int>(k))) {
          PaintServerNode(static_cast<int>(k));
        }
      }
    }
    if (out_.nodes.size() == defs) {
      out_.nodes.pop_back();
    }
    State root;
    root.space = root_space_;
    Node(0, 0, root, true);
    return std::move(out_);
  }

  size_t drawn_ = 0; ///< shapes and texts written

private:
  /** Inside a marker or a pattern: a marker or pattern there is never drawn. */
  bool InsidePaintServer(const int index) const {
    for (int parent = read_[static_cast<size_t>(index)].parent; parent >= 0;
         parent = read_[static_cast<size_t>(parent)].parent) {
      const Element element = read_[static_cast<size_t>(parent)].element;
      if (element == Element::Marker || element == Element::Pattern) {
        return true;
      }
    }
    return false;
  }

  bool Full() const { return out_.nodes.size() >= kSvgFigureMaxNodes || visits_ >= kMaxVisits; }

  const std::string* Value(const ReadNode& node, const std::string_view name) const {
    for (const auto& [attribute, value] : node.attributes) {
      if (attribute->name == name) {
        return &value;
      }
    }
    return nullptr;
  }

  /** A length attribute's number (0 when it is missing or not a plain length). */
  double Number(const ReadNode& node, const std::string_view name, const double otherwise = 0) const {
    const std::string* value = Value(node, name);
    double number = 0;
    bool percent = false;
    return value != nullptr && ReadLength(*value, number, percent) && !percent ? number : otherwise;
  }

  void PaintServerNode(const int index) {
    const ReadNode& node = read_[static_cast<size_t>(index)];
    if (!IsId(node.id) || ids_.at(node.id) != index || Full()) {
      return; // one with no id is never drawn; a later one with the same id is not the one named
    }
    State state;
    state.in_paint = node.element == Element::Marker || node.element == Element::Pattern;
    state.server = index;
    PaintServer server;
    server.element = node.element;
    if (node.element == Element::Marker) {
      const double width = Number(node, "markerWidth", 3);
      const double height = Number(node, "markerHeight", 3);
      if (width <= 0 || height <= 0) {
        return;
      }
      server.size = std::max(width, height);
      const std::string* units = Value(node, "markerUnits");
      server.stroke_units = units == nullptr || Trimmed(*units) != "userSpaceOnUse";
      Box box{0, 0, width, height};
      const std::string* view_box = Value(node, "viewBox");
      if (view_box != nullptr && !ReadViewBox(*view_box, box)) {
        return;
      }
      state.space = SpaceOf(box);
    } else if (node.element == Element::Pattern) {
      const std::string* units = Value(node, "patternUnits");
      const std::string* content_units = Value(node, "patternContentUnits");
      if (units == nullptr || Trimmed(*units) != "userSpaceOnUse" ||
          (content_units != nullptr && Trimmed(*content_units) != "userSpaceOnUse")) {
        return; // a tile measured by what it fills is not kept: its size is not known here
      }
      const double width = Number(node, "width");
      const double height = Number(node, "height");
      if (width <= 0 || height <= 0) {
        return;
      }
      Matrix transform;
      const std::string* pattern_transform = Value(node, "patternTransform");
      if (pattern_transform != nullptr && !ReadTransform(*pattern_transform, transform)) {
        return;
      }
      server.tile = std::max(width, height) * Stretch(transform);
      Box box{0, 0, width, height};
      const std::string* view_box = Value(node, "viewBox");
      if (view_box != nullptr && !ReadViewBox(*view_box, box)) {
        return;
      }
      state.space = SpaceOf(box);
    } else {
      state.space = root_space_; // a gradient's numbers are checked as any others
    }
    const size_t before = out_.nodes.size();
    if (!Node(index, 1, state, false)) {
      return;
    }
    server.nodes = out_.nodes.size() - before;
    servers_[node.id] = server;
  }

  /** Writes `index` and what it holds at `depth`; false when it was left out. */
  bool Node(const int index, const size_t depth, const State& parent, const bool root = false) {
    if (Full() || depth > kSvgFigureMaxDepth) {
      return false;
    }
    ++visits_;
    const ReadNode& node = read_[static_cast<size_t>(index)];
    if (node.element == Element::Count) {
      return TextNode(node, depth, parent);
    }
    if (parent.in_paint && (Bit(node.element) & kTexts) != 0) {
      return false; // a marker or pattern is drawn again at each use: a text there would be counted once, drawn often
    }
    if (node.element == Element::Symbol || node.element == Element::Defs) {
      return false; // drawn only where a `use` names it
    }
    if (node.element == Element::Use) {
      return Use(node, depth, parent);
    }
    const bool paint_server = node.element == Element::Marker || node.element == Element::Pattern ||
                              node.element == Element::LinearGradient || node.element == Element::RadialGradient;
    if (paint_server && index != parent.server) {
      return false; // written in the figure's defs (Write), once
    }
    State state = parent;
    DocumentFigureNode out{root ? "g" : NameOf(node.element), static_cast<uint16_t>(depth), {}, {}};
    if (!Attributes(node, root, state, out)) {
      return false;
    }
    if (node.element == Element::Stop) {
      // nothing more: a stop holds nothing
    } else if (((Bit(node.element) & (kShapes | kTexts)) != 0) && !Drawn(node, state, out)) {
      return false;
    }
    const size_t at = out_.nodes.size();
    out_.nodes.push_back(std::move(out));
    size_t stops = 0;
    for (const int child : node.children) {
      if (read_[static_cast<size_t>(child)].element == Element::Stop && ++stops > kMaxStops) {
        break;
      }
      Node(child, depth + 1, state);
    }
    if (node.element == Element::Text && out_.nodes.size() == at + 1) {
      out_.nodes.pop_back(); // a text with nothing in it
      --drawn_;
      return false;
    }
    return true;
  }

  bool TextNode(const ReadNode& node, const size_t depth, const State& state) {
    std::string text;
    size_t glyphs = 0;
    for (const char c : node.text) {
      const auto byte = static_cast<unsigned char>(c);
      text.push_back(byte < 0x20 ? ' ' : c); // control characters, line breaks: spaces
      glyphs += byte > 0x20 && (byte & 0xC0) != 0x80 ? 1 : 0;
    }
    if (text.empty() || text_bytes_ + text.size() > kSvgFigureMaxTextBytes) {
      return false;
    }
    // Glyphs stacked over each other cost the renderer their area each: all of them together cover a few figures.
    const double em = std::fabs(state.font_size) * Stretch(state.m) / std::sqrt(2.0);
    const double area = static_cast<double>(glyphs) * em * em;
    if (!(glyph_area_ + area <= kMaxGlyphFigures * state.space.size * state.space.size)) {
      return false;
    }
    glyph_area_ += area;
    text_bytes_ += text.size();
    out_.nodes.push_back({{}, static_cast<uint16_t>(depth), {}, std::move(text)});
    return true;
  }

  /** A `use`: a group where it stands, holding a copy of what it names. */
  bool Use(const ReadNode& node, const size_t depth, const State& parent) {
    const std::string* href = Value(node, "href");
    if (href == nullptr || parent.uses >= kMaxUses) {
      return false;
    }
    const std::string_view reference = Trimmed(*href);
    if (reference.empty() || reference.front() != '#') {
      return false; // another file's is never fetched
    }
    const auto found = ids_.find(std::string(reference.substr(1)));
    if (found == ids_.end()) {
      return false;
    }
    const int target = found->second;
    const Element element = read_[static_cast<size_t>(target)].element;
    if (element == Element::Svg || element == Element::Marker || element == Element::Pattern ||
        element == Element::LinearGradient || element == Element::RadialGradient || element == Element::Stop ||
        std::find(active_.begin(), active_.end(), target) != active_.end()) {
      return false; // a use that names itself or what holds it draws nothing
    }
    const double x = Number(node, "x");
    const double y = Number(node, "y");
    Matrix place{1, 0, 0, 1, x, y};
    if (element == Element::Symbol) {
      const ReadNode& symbol = read_[static_cast<size_t>(target)];
      const std::string* view_box = Value(symbol, "viewBox");
      Box box;
      if (view_box != nullptr && ReadViewBox(*view_box, box)) {
        const double width = Number(node, "width", box.width);
        const double height = Number(node, "height", box.height);
        std::string aspect = "xMidYMid";
        const std::string* aspect_value = Value(symbol, "preserveAspectRatio");
        if (aspect_value != nullptr) {
          ReadAspectRatio(*aspect_value, aspect);
        }
        if (width <= 0 || height <= 0) {
          return false;
        }
        place = Times(place, FitViewBox(box, width, height, aspect));
      }
    }
    State state = parent;
    state.copy = true;
    state.uses = parent.uses + 1;
    DocumentFigureNode group{"g", static_cast<uint16_t>(depth), {}, {}};
    if (!Attributes(node, false, state, group) || !ScalarFits(state.m, state.space, x) ||
        !ScalarFits(state.m, state.space, y)) {
      return false;
    }
    const double stretch = Stretch(Times(state.m, place));
    if (!(stretch >= 1e-6 && stretch <= 1e6)) {
      return false;
    }
    state.m = Times(state.m, place);
    // The group's transform: its own (Attributes), then where the use puts the copy.
    std::string transform = MatrixText(place);
    bool merged = false;
    for (auto& [name, value] : group.attributes) {
      if (name == "transform") {
        value += " " + transform;
        merged = true;
      }
    }
    if (!merged) {
      group.attributes.emplace_back("transform", std::move(transform));
    }
    const size_t at = out_.nodes.size();
    out_.nodes.push_back(std::move(group));
    active_.push_back(target);
    if (element == Element::Symbol) {
      State inside = state;
      DocumentFigureNode symbol_group{"g", static_cast<uint16_t>(depth + 1), {}, {}};
      if (Attributes(read_[static_cast<size_t>(target)], false, inside, symbol_group)) {
        out_.nodes.push_back(std::move(symbol_group));
        for (const int child : read_[static_cast<size_t>(target)].children) {
          Node(child, depth + 2, inside);
        }
      }
    } else {
      Node(target, depth + 1, state);
    }
    active_.pop_back();
    if (out_.nodes.size() == at + 1) {
      out_.nodes.pop_back(); // it drew nothing
      return false;
    }
    return true;
  }

  /**
   * The element's attributes checked and written to `out`, and what it passes on set in `state`; false when a value
   * of its geometry is out of reach (it is then left out).
   */
  bool Attributes(const ReadNode& node, const bool root, State& state, DocumentFigureNode& out) {
    const Element element = root ? Element::G : node.element;
    path_length_ = 0; // set by this element's points or path data, if it has any
    // The transform first: the element's own geometry is in the units after it.
    if (const std::string* value =
            Value(node, element == Element::LinearGradient || element == Element::RadialGradient ? "gradientTransform"
                        : element == Element::Pattern                                            ? "patternTransform"
                                                                                                 : "transform");
        value != nullptr && !root) {
      Matrix local;
      if (!ReadTransform(*value, local)) {
        return false;
      }
      const std::string_view name = element == Element::LinearGradient || element == Element::RadialGradient
                                        ? "gradientTransform"
                                    : element == Element::Pattern ? "patternTransform"
                                                                  : "transform";
      if (element != Element::Pattern && element != Element::LinearGradient && element != Element::RadialGradient) {
        const Matrix m = Times(state.m, local);
        const double stretch = Stretch(m);
        if (!(stretch >= 1e-6 && stretch <= 1e6)) {
          return false;
        }
        state.m = m;
      }
      out.attributes.emplace_back(name, MatrixText(local));
    }
    // The root, a `use` and a symbol are written as groups: their paint is kept, their geometry is the figure's or the
    // group's transform.
    const bool group = root || element == Element::Use || element == Element::Symbol;
    bool has_opacity = false;
    for (const auto& [attribute, value] : node.attributes) {
      if (group && attribute->elements != kPainted) {
        continue;
      }
      if (root && !attribute->inherited) {
        continue;
      }
      if (!KeptOn(*attribute, element) || attribute->kind == Kind::Href || attribute->kind == Kind::Transform) {
        continue;
      }
      std::string written;
      switch (KindOn(*attribute, element)) {
        case Kind::Length: {
          double number = 0;
          bool percent = false;
          if (!ReadLength(value, number, percent)) {
            continue;
          }
          if (percent) {
            if (std::fabs(number) > 1000) {
              return false;
            }
            written = FormatNumber(number) + "%";
          } else {
            if (attribute->name == "stroke-miterlimit") {
              number = std::clamp(number, 1.0, 100.0);
            } else if (attribute->name == "markerWidth" || attribute->name == "markerHeight" ||
                       attribute->name == "refX" || attribute->name == "refY" ||
                       ((Bit(element) & (kGradients | Bit(Element::Pattern))) != 0)) {
              // a paint server's own units: checked where it is drawn (PaintServer)
              if (std::fabs(number) > kLargestNumber) {
                continue;
              }
            } else if (!ScalarFits(state.m, state.space, number)) {
              if (attribute->inherited) {
                continue; // a stroke width or font size out of reach is left to its parent's
              }
              return false;
            }
            written = FormatNumber(number);
          }
          if (attribute->name == "stroke-width" && !percent) {
            state.stroke_width = number;
          }
          if (attribute->name == "font-size") {
            state.font_size = percent ? state.font_size * number / 100 : number;
          }
          break;
        }
        case Kind::Lengths: {
          std::vector<double> numbers;
          if (!ReadNumbers(value, numbers, kMaxListNumbers) || numbers.empty()) {
            continue;
          }
          for (const double number : numbers) {
            if (!ScalarFits(state.m, state.space, number)) {
              return false;
            }
            written += (written.empty() ? "" : " ") + FormatNumber(number);
          }
          break;
        }
        case Kind::Points: {
          std::vector<double> numbers;
          // A bad number ends the list (drawn up to it); a list longer than the segments left is not read through.
          ReadNumbers(value, numbers, 2 * (kSvgFigureMaxSegments - segments_) + 2);
          if (numbers.size() % 2 == 1) {
            numbers.pop_back();
          }
          if (numbers.empty() || segments_ + numbers.size() / 2 > kSvgFigureMaxSegments) {
            return false;
          }
          segments_ += numbers.size() / 2;
          path_length_ = 0;
          for (size_t k = 0; k + 1 < numbers.size(); k += 2) {
            if (!PointFits(state.m, state.space, numbers[k], numbers[k + 1])) {
              return false;
            }
            written += (k == 0 ? "" : " ") + FormatNumber(numbers[k]) + "," + FormatNumber(numbers[k + 1]);
            if (k >= 2) {
              path_length_ += std::hypot(numbers[k] - numbers[k - 2], numbers[k + 1] - numbers[k - 1]);
            }
          }
          if (node.element == Element::Polygon && numbers.size() >= 4) {
            path_length_ +=
                std::hypot(numbers[0] - numbers[numbers.size() - 2], numbers[1] - numbers[numbers.size() - 1]);
          }
          break;
        }
        case Kind::PathData: {
          PathRead path;
          if (!ReadPath(value, state.m, state.space, kSvgFigureMaxSegments - segments_, path) || path.text.empty()) {
            return false;
          }
          segments_ += path.segments;
          path_length_ = path.length;
          path.text.pop_back(); // the space after the last segment
          written = std::move(path.text);
          break;
        }
        case Kind::ViewBox: {
          Box box;
          if (!ReadViewBox(value, box)) {
            continue;
          }
          written = FormatNumber(box.x) + " " + FormatNumber(box.y) + " " + FormatNumber(box.width) + " " +
                    FormatNumber(box.height);
          break;
        }
        case Kind::AspectRatio:
          if (!ReadAspectRatio(value, written)) {
            continue;
          }
          break;
        case Kind::Paint: {
          std::string id;
          std::string_view rest;
          const bool stroke = attribute->name == "stroke";
          if (ReadUrl(value, id, rest)) {
            const auto server = servers_.find(id);
            const bool usable = server != servers_.end() && server->second.element != Element::Marker &&
                                !(state.in_paint && server->second.element == Element::Pattern);
            std::string fallback;
            if (!rest.empty() && !ReadColor(rest, fallback)) {
              fallback.clear();
            }
            if (usable) {
              written = "url(#" + id + ")" + (fallback.empty() ? "" : " " + fallback);
              (stroke ? state.stroke_pattern : state.fill_pattern) =
                  server->second.element == Element::Pattern ? id : std::string();
            } else {
              written = fallback.empty() ? "none" : fallback;
              (stroke ? state.stroke_pattern : state.fill_pattern).clear();
            }
          } else if (Trimmed(value) == "none") {
            written = "none";
            (stroke ? state.stroke_pattern : state.fill_pattern).clear();
          } else if (ReadColor(value, written)) {
            (stroke ? state.stroke_pattern : state.fill_pattern).clear();
          } else {
            continue;
          }
          if (stroke) {
            state.stroked = written != "none";
          }
          break;
        }
        case Kind::Color:
          if (!ReadColor(value, written)) {
            continue;
          }
          break;
        case Kind::MarkerRef: {
          std::string id;
          std::string_view rest;
          std::string& inherited = attribute->name == "marker-start" ? state.marker_start : state.marker_end;
          if (ReadUrl(value, id, rest)) {
            const auto server = servers_.find(id);
            if (server == servers_.end() || server->second.element != Element::Marker || state.in_paint) {
              id.clear();
            }
          } else if (Trimmed(value) != "none") {
            continue;
          }
          written = id.empty() ? "none" : "url(#" + id + ")";
          inherited = id;
          break;
        }
        case Kind::Fraction: {
          double number = 0;
          bool percent = false;
          if (!ReadLength(value, number, percent)) {
            continue;
          }
          number = std::clamp(percent ? number / 100 : number, 0.0, 1.0);
          if (attribute->name == "opacity") {
            if (number >= 1) {
              continue;
            }
            if (state.layers >= kMaxLayers || layer_count_ >= kMaxLayerCount || state.in_paint) {
              continue; // drawn opaque rather than as one more layer (a marker's or pattern's would be one each use)
            }
            has_opacity = true;
            ++layer_count_;
          }
          written = FormatNumber(number);
          break;
        }
        case Kind::Keyword: {
          const std::string_view word = Trimmed(value);
          if (word.empty() || word.find('|') != std::string_view::npos ||
              attribute->keywords.find("|" + std::string(word) + "|") == std::string_view::npos) {
            continue;
          }
          written = std::string(word);
          break;
        }
        case Kind::Angle: {
          const std::string_view word = Trimmed(value);
          if (word == "auto" || word == "auto-start-reverse") {
            written = std::string(word);
          } else {
            std::string_view rest = word;
            double angle = 0;
            if (!ReadNumber(rest, angle) || !(rest.empty() || rest == "deg")) {
              continue;
            }
            written = FormatNumber(std::fmod(angle, 360.0));
          }
          break;
        }
        case Kind::Dashes: {
          std::vector<double> numbers;
          const std::string_view word = Trimmed(value);
          if (word == "none") {
            state.dashes.clear();
            written = "none";
            break;
          }
          if (!ReadNumbers(value, numbers, 16) || numbers.empty() ||
              std::any_of(numbers.begin(), numbers.end(), [](const double n) { return n < 0; })) {
            continue;
          }
          double sum = 0;
          for (const double number : numbers) {
            sum += number;
            written += (written.empty() ? "" : " ") + FormatNumber(number);
          }
          if (sum <= 0) {
            state.dashes.clear();
            written = "none";
            break;
          }
          state.dashes = std::move(numbers);
          break;
        }
        case Kind::Href:
        case Kind::Transform:
          continue;
      }
      out.attributes.emplace_back(attribute->name, std::move(written));
    }
    if (node.element == Element::Marker || node.element == Element::Pattern ||
        node.element == Element::LinearGradient || node.element == Element::RadialGradient) {
      if (!root && !state.copy) {
        out.attributes.emplace(out.attributes.begin(), "id", node.id);
      }
    }
    if (has_opacity) {
      ++state.layers;
    }
    return true;
  }

  /** A shape or a text about to be drawn: what it inherits, bounded; false when it must be left out. */
  bool Drawn(const ReadNode& node, State& state, DocumentFigureNode& out) {
    const Element element = node.element;
    const auto set = [&out](const std::string_view name, std::string value) {
      for (auto& [have, written] : out.attributes) {
        if (have == name) {
          written = std::move(value);
          return;
        }
      }
      out.attributes.emplace_back(name, std::move(value));
    };
    // A text's size set higher up may be out of reach in its units.
    if ((Bit(element) & kTexts) != 0 && !ScalarFits(state.m, state.space, state.font_size)) {
      return false;
    }
    // A stroke width set higher up may be out of reach in this element's units.
    if (state.stroked && !ScalarFits(state.m, state.space, state.stroke_width)) {
      set("stroke", "none");
      state.stroked = false;
    }
    // Dashes: no more than kSvgFigureMaxDashes in the figure.
    if (state.stroked && !state.dashes.empty()) {
      double sum = 0;
      for (const double dash : state.dashes) {
        sum += dash;
      }
      const double entries =
          static_cast<double>(state.dashes.size() % 2 == 1 ? 2 * state.dashes.size() : state.dashes.size());
      const double length = Length(node, element);
      const double count = length < 0 ? -1 : std::ceil(length / sum * entries);
      if (count < 0 || static_cast<double>(dashes_) + count > static_cast<double>(kSvgFigureMaxDashes) ||
          !(dashed_length_ + length <= kMaxDashedLength)) {
        set("stroke-dasharray", "none");
        state.dashes.clear();
      } else {
        dashes_ += static_cast<size_t>(count);
        dashed_length_ += length;
      }
    }
    // Patterns: a tile no larger than a quarter of the figure, each drawing of one counted.
    for (const bool stroke : {false, true}) {
      std::string& id = stroke ? state.stroke_pattern : state.fill_pattern;
      if (id.empty()) {
        continue;
      }
      const auto server = servers_.find(id);
      const bool fits = server != servers_.end() && !state.in_paint &&
                        server->second.tile * Stretch(state.m) <= state.space.size / 4 &&
                        painted_ + server->second.nodes <= kSvgFigureMaxPaintedNodes;
      if (fits) {
        painted_ += server->second.nodes;
      } else {
        set(stroke ? "stroke" : "fill", "none");
        id.clear();
      }
    }
    // Markers: at a line's ends only, no larger than the figure, each drawing counted.
    if ((Bit(element) & kMarkable) != 0) {
      for (const bool start : {true, false}) {
        std::string& id = start ? state.marker_start : state.marker_end;
        if (id.empty()) {
          continue;
        }
        const auto server = servers_.find(id);
        bool fits = server != servers_.end() && !state.in_paint;
        if (fits) {
          const double scale = server->second.stroke_units ? state.stroke_width : 1;
          fits = std::fabs(scale) * server->second.size * Stretch(state.m) <= state.space.size &&
                 painted_ + server->second.nodes <= kSvgFigureMaxPaintedNodes;
        }
        if (fits) {
          painted_ += server->second.nodes;
        } else {
          set(start ? "marker-start" : "marker-end", "none");
          id.clear();
        }
      }
    } else if ((Bit(element) & kShapes) != 0) {
      // The renderer draws markers on every shape; only a line's ends have them here, so a rect or a circle that
      // inherits one says none (else they would be drawn unchecked and uncounted).
      for (const bool start : {true, false}) {
        std::string& id = start ? state.marker_start : state.marker_end;
        if (!id.empty()) {
          set(start ? "marker-start" : "marker-end", "none");
          id.clear();
        }
      }
    }
    if ((Bit(element) & kShapes) != 0 && segments_ + 4 > kSvgFigureMaxSegments) {
      return false;
    }
    if ((Bit(element) & kShapes) != 0) {
      segments_ += 4; // a rect, circle, ellipse or line counts as a few segments
      ++drawn_;
    } else if (element == Element::Text) {
      ++drawn_;
    }
    return true;
  }

  /** At least the length of a shape's outline in its own units; -1 when it is not known (a text, a percentage). */
  double Length(const ReadNode& node, const Element element) const {
    const auto has_percent = [this, &node](const std::string_view name) {
      const std::string* value = Value(node, name);
      return value != nullptr && value->find('%') != std::string::npos;
    };
    switch (element) {
      case Element::Line:
        if (has_percent("x1") || has_percent("y1") || has_percent("x2") || has_percent("y2")) {
          return -1;
        }
        return std::hypot(Number(node, "x2") - Number(node, "x1"), Number(node, "y2") - Number(node, "y1"));
      case Element::Rect:
        if (has_percent("width") || has_percent("height")) {
          return -1;
        }
        return 2 * (std::fabs(Number(node, "width")) + std::fabs(Number(node, "height")));
      case Element::Circle:
        return has_percent("r") ? -1 : 2 * kPi * std::fabs(Number(node, "r"));
      case Element::Ellipse:
        if (has_percent("rx") || has_percent("ry")) {
          return -1;
        }
        return 2 * kPi * std::max(std::fabs(Number(node, "rx")), std::fabs(Number(node, "ry")));
      case Element::Polyline:
      case Element::Polygon:
      case Element::Path:
        return path_length_; // as its points or path data were read (Attributes)
      default:
        return -1;
    }
  }

  const std::vector<ReadNode>& read_;
  Space root_space_;
  std::unordered_map<std::string, int> ids_;
  std::unordered_map<std::string, PaintServer> servers_;
  std::vector<int> active_; ///< the `use` targets being copied, innermost last
  DocumentFigure out_;
  size_t text_bytes_ = 0;
  double glyph_area_ = 0;    ///< the glyphs' ems squared, in the figure's units (kMaxGlyphFigures)
  size_t layer_count_ = 0;   ///< elements with an opacity (kMaxLayerCount)
  double dashed_length_ = 0; ///< dashed elements' lengths, in their own units (kMaxDashedLength)
  size_t segments_ = 0;
  size_t dashes_ = 0;
  size_t painted_ = 0;
  size_t visits_ = 0;
  double path_length_ = 0; ///< the last path read's
};

} // namespace

std::optional<DocumentFigure> ReadSvgFigure(const std::string_view svg) {
  if (svg.size() > kSvgFigureMaxBytes) {
    return std::nullopt;
  }
  Reader reader;
  if (!reader.Read(svg)) {
    return std::nullopt;
  }
  const ReadNode& root = reader.nodes_.front();
  const auto attribute = [&root](const std::string_view name) -> const std::string* {
    for (const auto& [known, value] : root.attributes) {
      if (known->name == name) {
        return &value;
      }
    }
    return nullptr;
  };
  const auto size = [&attribute](const std::string_view name) {
    const std::string* value = attribute(name);
    double number = 0;
    bool percent = false;
    return value != nullptr && ReadLength(*value, number, percent) && !percent && number > 0 ? number : 0.0;
  };
  double width = size("width");
  double height = size("height");
  Box box;
  const std::string* view_box = attribute("viewBox");
  if (view_box == nullptr || !ReadViewBox(*view_box, box)) {
    box = {0, 0, width > 0 ? width : 300, height > 0 ? height : 150};
  }
  if (width <= 0 && height <= 0) {
    width = box.width;
    height = box.height;
  } else if (width <= 0) {
    width = height * box.width / box.height;
  } else if (height <= 0) {
    height = width * box.height / box.width;
  }
  if (!(width > 0 && height > 0 && std::isfinite(width) && std::isfinite(height))) {
    return std::nullopt;
  }
  if (width < kSvgFigureMinSide && height < kSvgFigureMinSide) {
    return std::nullopt; // an icon
  }
  const double shrink = std::min(1.0, kSvgFigureMaxSide / std::max(width, height));
  Writer writer(reader.nodes_, SpaceOf(box));
  DocumentFigure figure = writer.Write();
  if (writer.drawn_ == 0) {
    return std::nullopt;
  }
  figure.view_box =
      FormatNumber(box.x) + " " + FormatNumber(box.y) + " " + FormatNumber(box.width) + " " + FormatNumber(box.height);
  if (const std::string* aspect = attribute("preserveAspectRatio")) {
    ReadAspectRatio(*aspect, figure.preserve_aspect_ratio);
  }
  figure.width = std::max(1, static_cast<int>(std::lround(width * shrink)));
  figure.height = std::max(1, static_cast<int>(std::lround(height * shrink)));
  return figure;
}

std::string FigureWords(const DocumentFigure& figure) {
  std::string words;
  for (const DocumentFigureNode& node : figure.nodes) {
    if (!node.name.empty()) {
      continue;
    }
    std::string_view text = node.text;
    while (!text.empty() && (text.front() == ' ')) {
      text.remove_prefix(1);
    }
    while (!text.empty() && (text.back() == ' ')) {
      text.remove_suffix(1);
    }
    if (!text.empty()) {
      words += (words.empty() ? "" : " ") + std::string(text);
    }
  }
  return words;
}

} // namespace pp::dude::present
