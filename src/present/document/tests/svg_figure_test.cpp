// An HTML file's inline SVG read as a figure (projects/in-app-reader IR010): only the allowlist is kept, every value is
// read and written again, `use` is drawn by copying, and a hostile figure stays bounded in what it keeps and draws.
#include "present/document/SvgFigure.h"

#include "present/document/HtmlText.h"
#include "present/document/tests/DocumentBlockPrint.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pp::dude::present {
namespace {

using Kind = DocumentBlock::Kind;

/** The figure's nodes as "depth name a=v ..." lines, a text as depth "text". */
std::string Tree(const DocumentFigure& figure) {
  std::string out;
  for (const DocumentFigureNode& node : figure.nodes) {
    out += std::to_string(node.depth) + " ";
    if (node.name.empty()) {
      out += "\"" + node.text + "\"";
    } else {
      out += std::string(node.name);
      for (const auto& [name, value] : node.attributes) {
        out += " " + std::string(name) + "=" + value;
      }
    }
    out += "\n";
  }
  return out;
}

std::string_view Attribute(const DocumentFigureNode& node, const std::string_view name) {
  for (const auto& [have, value] : node.attributes) {
    if (have == name) {
      return value;
    }
  }
  return {};
}

size_t CountNamed(const DocumentFigure& figure, const std::string_view name) {
  size_t count = 0;
  for (const DocumentFigureNode& node : figure.nodes) {
    count += node.name == name ? 1 : 0;
  }
  return count;
}

const DocumentFigureNode* FirstNamed(const DocumentFigure& figure, const std::string_view name) {
  for (const DocumentFigureNode& node : figure.nodes) {
    if (node.name == name) {
      return &node;
    }
  }
  return nullptr;
}

TEST(SvgFigureTest, ADiagramKeepsItsShapesTextAndSize) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0 6 640 136" xmlns="http://www.w3.org/2000/svg" font-family="Noto Sans CJK SC" font-size="13">
    <rect x="10" y="40" width="150" height="70" fill="none" stroke="#000" stroke-width="1.2"/>
    <text x="85" y="68" text-anchor="middle" font-weight="bold">您的电脑 &amp; more</text>
    <line x1="160" y1="75" x2="250" y2="75" stroke="#000"/>
    <polygon points="250,75 241,70 241,80" fill="#000"/>
  </svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(figure->view_box, "0 6 640 136");
  EXPECT_EQ(figure->width, 640);
  EXPECT_EQ(figure->height, 136);
  EXPECT_EQ(Tree(*figure),
            "0 g font-size=13\n"
            "1 rect x=10 y=40 width=150 height=70 fill=none stroke=#000 stroke-width=1.2\n"
            "1 text x=85 y=68 text-anchor=middle font-weight=bold\n"
            "2 \"您的电脑 & more\"\n"
            "1 line x1=160 y1=75 x2=250 y2=75 stroke=#000\n"
            "1 polygon points=250,75 241,70 241,80 fill=#000\n");
  EXPECT_EQ(FigureWords(*figure), "您的电脑 & more");
}

TEST(SvgFigureTest, ALargeFigureIsDrawnSmallerAndAnIconIsNoFigure) {
  const std::optional<DocumentFigure> wide =
      ReadSvgFigure(R"~(<svg width="3000" height="1500" viewBox="0 0 300 150"><rect width="10" height="10"/></svg>)~");
  ASSERT_TRUE(wide.has_value());
  EXPECT_EQ(wide->width, kSvgFigureMaxSide);
  EXPECT_EQ(wide->height, kSvgFigureMaxSide / 2);
  EXPECT_FALSE(ReadSvgFigure(R"~(<svg viewBox="0 0 24 24"><path d="M0 0L24 24"/></svg>)~").has_value());
  EXPECT_FALSE(ReadSvgFigure(R"~(<svg width="16" height="16"><rect width="16" height="16"/></svg>)~").has_value());
  // Nothing drawn: no figure.
  EXPECT_FALSE(ReadSvgFigure(R"~(<svg viewBox="0 0 400 300"><script>x()</script></svg>)~").has_value());
}

TEST(SvgFigureTest, OnlyTheAllowlistIsKept) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0 0 400 300" onload="steal()" style="background:url(https://example.org/a.png)">
  <style>rect { fill: url(https://example.org/b.png) }</style>
  <script>alert(1)</script>
  <foreignObject><div>html</div></foreignObject>
  <image href="https://example.org/c.png" width="10" height="10"/>
  <animate attributeName="x" to="100"/>
  <clipPath id="c"><rect width="1" height="1"/></clipPath>
  <title>Hidden title</title>
  <a href="https://example.org"><rect x="1" y="2" width="3" height="4" class="k" style="fill:red" onclick="x()"
      clip-path="url(#c)" fill="url(https://example.org/d.png) #f00" stroke="url(#c)" font-family="Evil"/></a>
  <svg><rect width="5" height="5"/></svg>
</svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(Tree(*figure),
            "0 g\n"
            "1 g\n"
            "2 rect x=1 y=2 width=3 height=4 fill=#f00 stroke=none\n");
}

TEST(SvgFigureTest, ValuesAreReadAndWrittenAgain) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0,0,400,300"><path d="M4,8 V5 a4,4 0 0 1 8,0 V8 M1e1 .5l-0 2e-1z" stroke-dasharray="2,2"
  stroke="RGB( 10, 20 ,30 )" fill="CurrentColor" transform="translate(10) rotate(90)" opacity="150%"/>
  <path d="M0 0 a1 1 0 018 0"/>
  <path d="L1 1"/>
  <rect x="1px" y="5%" width="2" height="2" fill="#12" stroke="red; x" fill-rule="nonzero" stroke-linecap="evil"/>
</svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(Tree(*figure),
            "0 g\n"
            "1 path transform=matrix(0 1 -1 0 10 0) d=M 4,8 V 5 a 4,4,0,0,1,8,0 V 8 M 10,0.5 l 0,0.2 z "
            "stroke-dasharray=2 2 stroke=rgb(10,20,30) fill=currentColor\n"
            "1 path d=M 0,0 a 1,1,0,0,1,8,0\n"
            "1 rect x=1 y=5% width=2 height=2 fill-rule=nonzero\n");
}

TEST(SvgFigureTest, AUseIsDrawnAsACopyOfWhatItNames) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0 0 680 300">
  <defs>
    <symbol id="phone" viewBox="0 0 20 32">
      <rect x="1" y="1" width="18" height="30" rx="3" fill="#fff" stroke="#000"/>
    </symbol>
    <circle id="dot" r="4"/>
  </defs>
  <use href="#phone" x="44" y="54" width="40" height="64"/>
  <use xlink:href="#dot" x="10" y="10" fill="red"/>
  <use href="#missing"/>
  <use href="other.svg#phone"/>
</svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(Tree(*figure),
            "0 g\n"
            "1 g transform=matrix(2 0 0 2 44 54)\n"
            "2 g\n"
            "3 rect x=1 y=1 width=18 height=30 rx=3 fill=#fff stroke=#000\n"
            "1 g fill=red transform=matrix(1 0 0 1 10 10)\n"
            "2 circle r=4\n");
  EXPECT_EQ(CountNamed(*figure, "use"), 0U);
  EXPECT_EQ(CountNamed(*figure, "symbol"), 0U);
}

TEST(SvgFigureTest, MarkersPatternsAndGradientsAreDefinedOnceAndReferencedByTheirIds) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0 0 680 196">
  <line x1="20" y1="44" x2="660" y2="44" stroke="#000" stroke-width="1.8" marker-end="url(#arr)"
        marker-mid="url(#arr)"/>
  <rect x="10" y="10" width="100" height="50" fill="url(#hatch)" stroke="url('#g') blue"/>
  <defs>
    <pattern id="hatch" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
      <line x1="0" y1="0" x2="0" y2="6" stroke="#000" stroke-width="0.8"/>
    </pattern>
    <marker id="arr" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7"
            orient="auto-start-reverse">
      <path d="M0,0 L10,5 L0,10 z" fill="url(#hatch)" marker-end="url(#arr)"/>
    </marker>
    <linearGradient id="g" x2="100%"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#000"/>
    </linearGradient>
  </defs>
</svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(Tree(*figure),
            "0 defs\n"
            "1 linearGradient id=g x2=100%\n"
            "2 stop offset=0 stop-color=#fff\n"
            "2 stop offset=1 stop-color=#000\n"
            "1 pattern id=hatch patternTransform=matrix(0.7071068 0.7071068 -0.7071068 0.7071068 0 0) width=6 "
            "height=6 patternUnits=userSpaceOnUse\n"
            "2 line x1=0 y1=0 x2=0 y2=6 stroke=#000 stroke-width=0.8\n"
            "1 marker id=arr viewBox=0 0 10 10 refX=9 refY=5 markerWidth=7 markerHeight=7 "
            "orient=auto-start-reverse\n"
            "2 path d=M 0,0 L 10,5 L 0,10 z fill=none marker-end=none\n"
            "0 g\n"
            "1 line x1=20 y1=44 x2=660 y2=44 stroke=#000 stroke-width=1.8 marker-end=url(#arr)\n"
            "1 rect x=10 y=10 width=100 height=50 fill=url(#hatch) stroke=url(#g) blue\n");
}

TEST(SvgFigureTest, PointsAndLengthsOutOfReachLeaveTheirElementOut) {
  const std::optional<DocumentFigure> figure = ReadSvgFigure(
      R"~(<svg viewBox="0 0 100 100">
  <rect width="10" height="10"/>
  <rect x="1e6" width="10" height="10"/>
  <circle cx="50" cy="50" r="5000"/>
  <path d="M0 0 L 1e6 0"/>
  <path d="M0 0 l 500 0 l 500 0"/>
  <g transform="scale(1e5)"><rect width="10" height="10"/><text x="0" y="0">big</text></g>
  <g transform="scale(1e-9)"><rect width="10" height="10"/></g>
  <polyline points="0,0 99999,0"/>
  <text font-size="1e6" x="1" y="1">huge</text>
</svg>)~");
  ASSERT_TRUE(figure.has_value());
  EXPECT_EQ(CountNamed(*figure, "rect"), 1U);
  EXPECT_EQ(CountNamed(*figure, "circle"), 0U);
  EXPECT_EQ(CountNamed(*figure, "path"), 0U);
  EXPECT_EQ(CountNamed(*figure, "polyline"), 0U);
  // The huge font size is left to the default, which fits.
  ASSERT_EQ(CountNamed(*figure, "text"), 1U);
  EXPECT_EQ(Attribute(*FirstNamed(*figure, "text"), "font-size"), "");
}

TEST(SvgFigureTest, DashesMarkersAndPatternsPastTheirBoundsAreNotDrawn) {
  std::string svg = R"~(<svg viewBox="0 0 800 800">)~";
  // Each line is 790 long: 0.01 dashes would be 158,000 of them.
  svg += R"~(<line x1="5" y1="5" x2="795" y2="5" stroke="#000" stroke-dasharray="0.005 0.005"/>)~";
  svg += R"~(<line x1="5" y1="9" x2="795" y2="9" stroke="#000" stroke-dasharray="4 4"/>)~";
  // A tile scaled past a quarter of the figure, and an arrow the size of eight figures.
  svg += R"~(<pattern id="p" width="10" height="10" patternUnits="userSpaceOnUse" patternTransform="scale(1000)">)~"
         R"~(<rect width="5" height="5"/></pattern>)~";
  svg += R"~(<marker id="m" markerWidth="10" markerHeight="10"><rect width="5" height="5"/></marker>)~";
  svg += R"~(<rect width="100" height="100" fill="url(#p)"/>)~";
  svg += R"~(<line x1="5" y1="20" x2="50" y2="20" stroke="#000" stroke-width="700" marker-end="url(#m)"/>)~";
  svg += "</svg>";
  const std::optional<DocumentFigure> figure = ReadSvgFigure(svg);
  ASSERT_TRUE(figure.has_value());
  std::vector<const DocumentFigureNode*> lines;
  for (const DocumentFigureNode& node : figure->nodes) {
    if (node.name == "line" && node.depth == 1) {
      lines.push_back(&node);
    }
  }
  ASSERT_EQ(lines.size(), 3U);
  EXPECT_EQ(Attribute(*lines[0], "stroke-dasharray"), "none");
  EXPECT_EQ(Attribute(*lines[1], "stroke-dasharray"), "4 4");
  EXPECT_EQ(Attribute(*lines[2], "marker-end"), "none");
  const DocumentFigureNode* filled = nullptr;
  for (const DocumentFigureNode& node : figure->nodes) {
    if (node.name == "rect" && node.depth == 1) {
      filled = &node;
    }
  }
  ASSERT_NE(filled, nullptr);
  EXPECT_EQ(Attribute(*filled, "fill"), "none");
}

// The hostile-input review's cases (IR010): what the renderer would draw past the bounds, checked or left out.
TEST(SvgFigureTest, OnlyALinesEndsHaveMarkersAndAMarkerHasNoTextOrOpacity) {
  std::string svg = R"~(<svg viewBox="0 0 800 800">)~";
  svg += R"~(<marker id="m" markerWidth="10" markerHeight="10"><circle r="3"/><text>label</text>)~"
         R"~(<rect width="2" height="2" opacity="0.5"/></marker>)~";
  svg += R"~(<g marker-start="url(#m)" marker-end="url(#m)">)~"
         R"~(<rect width="10" height="10"/><circle cx="50" cy="50" r="5"/><path d="M 0,0 L 100,100"/></g>)~";
  svg += "</svg>";
  const std::optional<DocumentFigure> figure = ReadSvgFigure(svg);
  ASSERT_TRUE(figure.has_value());
  const DocumentFigureNode* rect = nullptr;
  const DocumentFigureNode* circle = nullptr;
  const DocumentFigureNode* path = nullptr;
  for (const DocumentFigureNode& node : figure->nodes) {
    if (node.depth == 2 && node.name == "rect") {
      rect = &node;
    } else if (node.depth == 2 && node.name == "circle") {
      circle = &node;
    } else if (node.depth == 2 && node.name == "path") {
      path = &node;
    }
  }
  ASSERT_TRUE(rect != nullptr && circle != nullptr && path != nullptr) << Tree(*figure);
  EXPECT_EQ(Attribute(*rect, "marker-start"), "none") << "the renderer would draw it on every shape";
  EXPECT_EQ(Attribute(*circle, "marker-end"), "none");
  EXPECT_TRUE(Attribute(*path, "marker-start").empty()) << "a path keeps what it inherits";
  EXPECT_EQ(CountNamed(*figure, "text"), 0U) << "drawn at each use, counted once";
  EXPECT_EQ(Tree(*figure).find("opacity"), std::string::npos) << "a layer at each use";
}

TEST(SvgFigureTest, TheControlPointATOrAnSReflectsIsCheckedAsAnyOther) {
  // Each T reflects the last control point further out: 1,400 units a step, past the reach (8 figures) in a few.
  std::string chain = "M -650,50 Q -650,50 750,50";
  for (int k = 0; k < 20; ++k) {
    chain += " T -650,50 T 750,50";
  }
  EXPECT_FALSE(ReadSvgFigure(R"~(<svg viewBox="0 0 100 100"><path d=")~" + chain + R"~("/></svg>)~").has_value());
  const std::optional<DocumentFigure> near =
      ReadSvgFigure(R"~(<svg viewBox="0 0 100 100"><path d="M 0,0 C 10,0 20,10 30,30 S 50,60 60,60 T 90,90"/></svg>)~");
  ASSERT_TRUE(near.has_value());
  EXPECT_EQ(Attribute(*FirstNamed(*near, "path"), "d"), "M 0,0 C 10,0,20,10,30,30 S 50,60,60,60 T 90,90");
}

TEST(SvgFigureTest, GlyphsCoverAFewFiguresAtMostAndLayersAndDashedLengthsAreCounted) {
  // Glyphs as large as the figure, stacked: no more than kMaxGlyphFigures (16) figures of them.
  std::string svg = R"~(<svg viewBox="0 0 100 100">)~";
  for (int k = 0; k < 40; ++k) {
    svg += R"~(<text x="0" y="90" font-size="100">W</text>)~";
  }
  svg += "</svg>";
  const std::optional<DocumentFigure> glyphs = ReadSvgFigure(svg);
  ASSERT_TRUE(glyphs.has_value());
  EXPECT_EQ(CountNamed(*glyphs, "text"), 16U);

  // Opacity on many siblings: each is a layer the renderer draws apart; past 64 they are drawn opaque.
  svg = R"~(<svg viewBox="0 0 100 100">)~";
  for (int k = 0; k < 100; ++k) {
    svg += R"~(<rect width="100" height="100" opacity="0.5"/>)~";
  }
  svg += "</svg>";
  const std::optional<DocumentFigure> layers = ReadSvgFigure(svg);
  ASSERT_TRUE(layers.has_value());
  size_t translucent = 0;
  for (const DocumentFigureNode& node : layers->nodes) {
    translucent += Attribute(node, "opacity").empty() ? 0 : 1;
  }
  EXPECT_EQ(translucent, 64U);

  // A dashed curve far larger in its own units than drawn: the renderer cuts it in those units.
  const std::optional<DocumentFigure> dashed = ReadSvgFigure(
      R"~(<svg viewBox="0 0 400 400"><path transform="scale(0.000001)" fill="none" stroke="#000" )~"
      R"~(stroke-dasharray="10000000 10000000" d="M 0,0 C 10000000,0 10000000,10000000 0,10000000"/></svg>)~");
  ASSERT_TRUE(dashed.has_value());
  EXPECT_EQ(Attribute(*FirstNamed(*dashed, "path"), "stroke-dasharray"), "none");
}

TEST(SvgFigureTest, ALongPointsListUsedOverAndOverIsNotReadThroughEachTime) {
  // 32,768 points, reached by 8 uses of 8 uses of 8: each copy would read the whole list again.
  std::string points;
  for (int k = 0; k < 32768; ++k) {
    points += "1,1 ";
  }
  std::string svg = R"~(<svg viewBox="0 0 100 100"><defs><polyline id="p0" points=")~" + points + R"~("/>)~";
  for (int level = 1; level <= 3; ++level) {
    svg += "<g id=\"p" + std::to_string(level) + "\">";
    for (int k = 0; k < 8; ++k) {
      svg += "<use href=\"#p" + std::to_string(level - 1) + "\"/>";
    }
    svg += "</g>";
  }
  svg += R"~(</defs><use href="#p3"/></svg>)~";
  const auto start = std::chrono::steady_clock::now();
  (void)ReadSvgFigure(svg);
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(1));
}

TEST(SvgFigureTest, UsesOfUsesThatDrawNothingStillEndSoon) {
  // Ten uses of ten uses of ... an empty group, eight deep: 10^8 copies if each were followed.
  std::string svg = R"~(<svg viewBox="0 0 400 300"><defs><g id="a0"></g>)~";
  for (int level = 1; level <= 8; ++level) {
    svg += "<g id=\"a" + std::to_string(level) + "\">";
    for (int k = 0; k < 10; ++k) {
      svg += "<use href=\"#a" + std::to_string(level - 1) + "\"/>";
    }
    svg += "</g>";
  }
  svg += R"~(</defs><use href="#a8"/><rect width="5" height="5"/><g id="self"><use href="#self"/></g></svg>)~";
  const auto started = std::chrono::steady_clock::now();
  const std::optional<DocumentFigure> figure = ReadSvgFigure(svg);
  EXPECT_LT(std::chrono::steady_clock::now() - started, std::chrono::seconds(2));
  ASSERT_TRUE(figure.has_value());
  EXPECT_LE(figure->nodes.size(), kSvgFigureMaxNodes);
}

TEST(SvgFigureTest, CopiesStopAtTheNodeBound) {
  // A use of a group of 64 rects, 64 times: 4096 rects, more than a figure keeps.
  std::string svg = R"~(<svg viewBox="0 0 400 300"><defs><g id="many">)~";
  for (int k = 0; k < 64; ++k) {
    svg += R"~(<rect width="1" height="1"/>)~";
  }
  svg += "</g></defs>";
  for (int k = 0; k < 64; ++k) {
    svg += R"~(<use href="#many"/>)~";
  }
  svg += "</svg>";
  const std::optional<DocumentFigure> figure = ReadSvgFigure(svg);
  ASSERT_TRUE(figure.has_value());
  EXPECT_LE(figure->nodes.size(), kSvgFigureMaxNodes);
  EXPECT_GE(figure->nodes.size(), kSvgFigureMaxNodes - 1); // a copy cut short drops its empty group
}

TEST(SvgFigureTest, TooDeepTooManyOrTooLongIsNoFigure) {
  std::string deep = R"~(<svg viewBox="0 0 400 300">)~";
  for (int k = 0; k < 300; ++k) {
    deep += "<g>";
  }
  deep += R"~(<rect width="1" height="1"/></svg>)~";
  EXPECT_FALSE(ReadSvgFigure(deep).has_value());

  std::string many = R"~(<svg viewBox="0 0 400 300">)~";
  for (size_t k = 0; k <= kSvgFigureMaxReadElements; ++k) {
    many += "<g/>";
  }
  many += R"~(<rect width="1" height="1"/></svg>)~";
  EXPECT_FALSE(ReadSvgFigure(many).has_value());

  std::string long_svg = R"~(<svg viewBox="0 0 400 300"><rect width="1" height="1"/>)~";
  long_svg += std::string(kSvgFigureMaxBytes, ' ') + "</svg>";
  EXPECT_FALSE(ReadSvgFigure(long_svg).has_value());

  // 40 groups deep: those past kSvgFigureMaxDepth are left out, the rest kept.
  std::string nested = R"~(<svg viewBox="0 0 400 300">)~";
  for (int k = 0; k < 40; ++k) {
    nested += R"~(<g><rect width="1" height="1"/>)~";
  }
  nested += "</svg>";
  const std::optional<DocumentFigure> kept = ReadSvgFigure(nested);
  ASSERT_TRUE(kept.has_value());
  for (const DocumentFigureNode& node : kept->nodes) {
    EXPECT_LE(node.depth, kSvgFigureMaxDepth);
  }
}

TEST(SvgFigureTest, TextIsBoundedAndHasNoControlCharacters) {
  std::string svg = R"~(<svg viewBox="0 0 400 300"><text x="1" y="1">a)~" + std::string("\x01\n\t") + "b</text>";
  for (int k = 0; k < 40; ++k) {
    svg += "<text x=\"1\" y=\"1\">" + std::string(512, 'x') + "</text>";
  }
  svg += "</svg>";
  const std::optional<DocumentFigure> figure = ReadSvgFigure(svg);
  ASSERT_TRUE(figure.has_value());
  size_t text = 0;
  for (const DocumentFigureNode& node : figure->nodes) {
    text += node.text.size();
  }
  EXPECT_LE(text, kSvgFigureMaxTextBytes);
  EXPECT_EQ(figure->nodes[2].text, "a   b");
}

TEST(SvgFigureTest, AnHtmlPagesFigureIsABlockBetweenItsParagraphs) {
  const std::vector<DocumentBlock> blocks = HtmlBlocks(
      R"~(<p>Before <svg width="12" height="12"><path d="M0 0L5 5"/></svg> icon</p>
<figure><svg viewBox="0 0 300 100"><text x="10" y="20">Label</text><rect width="5" height="5"/></svg>
<figcaption>Caption</figcaption></figure>
<table><tr><td>Cell <svg viewBox="0 0 300 100"><rect width="5" height="5"/></svg></td></tr></table>
<svg viewBox="0 0 300 100"><svg><text>inner</text></svg><circle r="3"/></svg><p>After</p>)~");
  ASSERT_EQ(blocks.size(), 6U);
  EXPECT_EQ(blocks[0].kind, Kind::Paragraph);
  EXPECT_EQ(blocks[0].text, "Before icon");
  EXPECT_EQ(blocks[1].kind, Kind::Figure);
  EXPECT_EQ(blocks[1].text, "Label");
  EXPECT_EQ(blocks[1].figure.width, 300);
  EXPECT_EQ(blocks[2].kind, Kind::Paragraph);
  EXPECT_EQ(blocks[2].text, "Caption");
  EXPECT_EQ(blocks[3].kind, Kind::Table); // a figure in a cell is left out
  EXPECT_EQ(blocks[3].text, "Cell");
  EXPECT_EQ(blocks[4].kind, Kind::Figure); // its inner svg left out, its own end tag found past it
  EXPECT_EQ(blocks[4].text, "");
  EXPECT_EQ(blocks[5].text, "After");
  EXPECT_EQ(DocumentBlockBytes(blocks[1]), kDocumentBlockMaxBytes);
  EXPECT_EQ(SplitLongBlocks(blocks), blocks); // a figure is never cut
}

} // namespace
} // namespace pp::dude::present
