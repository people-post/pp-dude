// A document's styled text and tables as the page draws them (DocumentMarkup, projects/in-app-reader IR010): the app
// writes every element and the document's text is all escaped, so nothing in a file adds an element, an attribute or a
// binding; on the real page and stylesheets the styles show, a table's cells sit in a grid, and a wide table scrolls
// sideways inside its block while the page does not.
#include "view/document/DocumentMarkup.h"
#include "view/document/DocumentModel.h"
#include "view/shell/DataModelHost.h"

#include <ui/core/Core.h>
#include <ui/dom/Context.h>
#include <ui/dom/Element.h>
#include <ui/dom/ElementDocument.h>
#include <ui/dom/ElementText.h>
#include <ui/layout/Box.h>
#include <ui/paint/RenderInterface.h>
#include <ui/style/ComputedValues.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace pp::dude::view {
namespace {

TEST(DocumentMarkupTest, StyledTextIsEscapedAndEachStyledStretchIsASpan) {
  EXPECT_EQ(StyledTextMarkup("plain <b>&\"{{x}}\"</b>", {}),
            "plain &lt;b&gt;&amp;&quot;&#123;&#123;x&#125;&#125;&quot;"
            "&lt;/b&gt;");
  EXPECT_EQ(
      StyledTextMarkup("a bold both code", {{2, kTextBold}, {7, kTextBold | kTextItalic}, {11, 0}, {12, kTextCode}}),
      "a <span class=\"document-bold\">bold </span><span class=\"document-bold document-italic\">both</span> "
      "<span class=\"document-code\">code</span>");
  EXPECT_EQ(StyledTextMarkup("ab", {{1, 0x80 | kTextItalic}}), "a<span class=\"document-italic\">b</span>")
      << "unknown bits leave nothing";
  EXPECT_EQ(StyledTextMarkup("abc", {{2, kTextBold}, {1, kTextCode}, {99, kTextItalic}}),
            "ab<span class=\"document-bold\">c</span>")
      << "a run out of order or past the text is ignored";
}

TEST(DocumentMarkupTest, AFigureIsTheAppsSvgWithEveryValueAndTextEscaped) {
  Figure figure{"0 0 300 100", "xMinYMin meet", 300, 100, {}};
  figure.nodes = {
      {"g", 0, {{"fill", "#000"}}, {}},
      {"text", 1, {{"x", "1"}, {"y", "\"><script>{{x}}"}}, {}},
      {{}, 2, {}, "a <b> & {{document_note}}"},
      {"rect", 1, {{"width", "5"}, {"height", "5"}}, {}},
      {"text", 1, {}, {}},
      {"tspan", 2, {}, {}},
      {{}, 3, {}, "\xE4\xBD\xA0\xE5\xA5\xBD"}, // 你好
      {"line", 5, {{"x1", "2"}}, {}},          // deeper by more than one: one deeper
  };
  EXPECT_EQ(FigureMarkup(figure),
            "<svg class=\"document-figure\" width=\"300\" height=\"100\" viewBox=\"0 0 300 100\" "
            "preserveAspectRatio=\"xMinYMin meet\">"
            "<g fill=\"#000\"><text x=\"1\" y=\"&quot;&gt;&lt;script&gt;&#123;&#123;x&#125;&#125;\" "
            "font-family=\"pp-figure\">a &lt;b&gt; &amp; &#123;&#123;document_note&#125;&#125;</text>"
            "<rect width=\"5\" height=\"5\"></rect>"
            "<text font-family=\"pp-figure-cjk\"><tspan>\xE4\xBD\xA0\xE5\xA5\xBD<line "
            "x1=\"2\"></line></tspan></text></g></svg>");
  Figure bad = figure;
  bad.nodes[3].name = "rect onload";
  EXPECT_EQ(FigureMarkup(bad), "") << "a name no allowlist holds";
  bad = figure;
  bad.nodes[3].attributes.push_back({"1x", "0"});
  EXPECT_EQ(FigureMarkup(bad), "") << "a name starts with a letter";
  bad = figure;
  bad.nodes[3].attributes.push_back({"font-family", "Evil"});
  EXPECT_EQ(FigureMarkup(bad), "") << "the app names the font";
  EXPECT_EQ(FigureMarkup({"0 0 1 1", "", 0, 10, figure.nodes}), "");
  EXPECT_EQ(FigureMarkup({"0 0 1 1", "", 10, 10, {}}), "");
}

/** The markup without its columns' widths (ATablesColumnsShareItsWidthByTheirLongestTexts has them). */
std::string WithoutColumns(const std::string& markup) {
  return std::regex_replace(markup, std::regex("<col style=\"width: [0-9.]+(%|em)\"></col>"), "");
}

TEST(DocumentMarkupTest, ATableIsRowsOfCellsWithClampedSpans) {
  EXPECT_EQ(WithoutColumns(TableMarkup({{{"Stop", {}, true}, {"<i>", {}, true, 2}},
                                        {{"A", {{0, kTextBold}}, false, 99, -3}, {"", {}, false, 1, 16}}})),
            "<table class=\"document-table\"><tr><td class=\"document-cell document-cell--head\">Stop</td>"
            "<td class=\"document-cell document-cell--head\" colspan=\"2\">&lt;i&gt;</td></tr>"
            "<tr><td class=\"document-cell\" colspan=\"16\"><span class=\"document-bold\">A</span></td>"
            "<td class=\"document-cell\" rowspan=\"16\"></td></tr></table>");
}

// A column's longest text alone in it, in ems (a wide character 1, others about half), sets its width: a short one (at
// most 6) keeps it on one line while the short ones fit in 14 together, the others share the rest by theirs, 3 to 16.
// A row span from above moves a row's cells right. One column, or none, writes no widths.
TEST(DocumentMarkupTest, ATablesColumnsShareItsWidthByTheirLongestTexts) {
  const std::string markup = TableMarkup({{{"方向", {}, true}, {"事项", {}, true}, {"说明", {}, true}},
                                          {{"端到端加密", {}, false, 1, 2}, {"软件层面"}, {std::string(30, 'x')}},
                                          {{"硬件层面硬件层面"}, {"短"}},
                                          {{"a whole row", {}, false, 3}}});
  EXPECT_EQ(markup.substr(0, markup.find("<tr>")),
            "<table class=\"document-table\"><col style=\"width: 6.4em\"></col><col style=\"width: 800%\"></col>"
            "<col style=\"width: 1600%\"></col>")
      << "5 ems, short (and its padding, and a little to spare); 8 under the span; 30 x 0.55 = 16.5, at most 16; the "
         "row spanning all three adds nothing";
  const std::string all_short = TableMarkup({{{"一二三"}, {"一二三"}, {"一二三"}, {"一二三"}, {"一二三"}}});
  EXPECT_EQ(all_short.find("em\""), std::string::npos) << "no long column: all share alike";
  const std::string many_short = TableMarkup(
      {{{"一二三四五"}, {"一二三四五"}, {"一二三四五"}, {"x y z"}}, {{"a"}, {"b"}, {"c"}, {std::string(40, 'w')}}});
  EXPECT_EQ(many_short.find("em\""), std::string::npos) << "15 ems of short columns: too wide to keep, all share";
  EXPECT_EQ(TableMarkup({{{"one column"}}}).find("<col"), std::string::npos);
}

class NullRender : public ui::RenderInterface {
public:
  ui::CompiledGeometryHandle CompileGeometry(ui::Span<const ui::Vertex>, ui::Span<const int>) override { return 1; }
  void RenderGeometry(ui::CompiledGeometryHandle, ui::Vector2f, ui::TextureHandle) override {}
  void ReleaseGeometry(ui::CompiledGeometryHandle) override {}
  ui::TextureHandle LoadTexture(ui::Vector2i&, const ui::String&) override { return 0; }
  ui::TextureHandle GenerateTexture(ui::Span<const ui::byte>, ui::Vector2i) override { return 1; }
  void ReleaseTexture(ui::TextureHandle) override {}
  void EnableScissorRegion(bool) override {}
  void SetScissorRegion(ui::Rectanglei) override {}
};

std::string Asset(const char* relative) {
  std::ifstream in(std::string(PP_BROWSER_ASSETS_DIR) + "/" + relative, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
  return text;
}

/** The text an element draws, its shown descendants' in order (data-if keeps hidden elements in the document). */
std::string TextOf(ui::Element* element) {
  if (auto* text = dynamic_cast<ui::ElementText*>(element)) {
    return text->GetText();
  }
  if (element->GetComputedValues().display() == ui::Style::Display::None) {
    return "";
  }
  std::string out;
  for (int i = 0; i < element->GetNumChildren(); ++i) {
    out += TextOf(element->GetChild(i));
  }
  return out;
}

int CountTag(ui::Element* element, const std::string& tag) {
  int count = element->GetTagName() == tag ? 1 : 0;
  for (int i = 0; i < element->GetNumChildren(); ++i) {
    count += CountTag(element->GetChild(i), tag);
  }
  return count;
}

class DocumentMarkupPageTest : public testing::Test {
protected:
  void SetUp() override {
    ui::SetRenderInterface(&renderer);
    initialized = ui::Initialise();
    ASSERT_TRUE(initialized);
    for (const char* face : {"Inter-Regular.ttf", "Inter-Bold.ttf"}) {
      ASSERT_TRUE(ui::LoadFontFace(std::string(PP_BROWSER_ASSETS_DIR) + "/fonts/" + face));
    }
    context = ui::CreateContext("document-markup-test", {390, 844});
    ASSERT_NE(context, nullptr);
    context->ActivateTheme("light", true);
    ASSERT_TRUE(model.RegisterModel(context));
  }
  void TearDown() override {
    DataModelHost::Instance().Clear();
    if (context) {
      ui::RemoveContext("document-markup-test");
    }
    if (initialized) {
      ui::Shutdown();
    }
    ui::SetRenderInterface(nullptr);
  }

  void Load() {
    const std::string view = std::regex_replace(Asset("views/document.rml"), std::regex(R"(\{\{i18n:[^}]*\}\})"), "x");
    const std::string rml = "<rml><head><style>" + Asset("themes/components.rcss") + Asset("themes/colors-light.rcss") +
                            "</style></head><body style=\"padding: 0; font-family: Inter; font-size: 15dp;\">"
                            "<div style=\"position: absolute; top: 0; left: 0; width: 390dp; height: 600dp;\">" +
                            view + "</div></body></rml>";
    document = context->LoadDocumentFromMemory(rml);
    ASSERT_NE(document, nullptr);
    document->Show();
    context->Update();
    context->Update();
    page = document->QuerySelector(".document-page");
    ASSERT_NE(page, nullptr);
  }

  /** The drawn blocks, top to bottom (not data-for's hidden template). */
  std::vector<ui::Element*> Blocks() const {
    std::vector<ui::Element*> blocks;
    for (int i = 0; i < page->GetNumChildren(); ++i) {
      ui::Element* child = page->GetChild(i);
      if (child->IsClassSet("document-block") && !child->HasAttribute("data-for")) {
        blocks.push_back(child);
      }
    }
    return blocks;
  }

  NullRender renderer;
  bool initialized = false;
  ui::Context* context = nullptr;
  ui::ElementDocument* document = nullptr;
  ui::Element* page = nullptr;
  DocumentModel model;
};

TEST_F(DocumentMarkupPageTest, AStyledBlocksTextIsDrawnAsTextWithItsStyles) {
  const std::string text = "a <b>bold</b> {{document_note}} &amp; code";
  DocumentModel::Row styled{"p", "", text};
  styled.styles = {{2, kTextBold}, {13, 0}, {38, kTextCode}};
  model.Show({styled, {"p", "", "plain {{document_note}} <i>"}}, "the note");
  Load();
  const std::vector<ui::Element*> blocks = Blocks();
  ASSERT_EQ(blocks.size(), 2u);
  EXPECT_EQ(TextOf(blocks[0]), text) << "markup, a binding and an entity in a document are its text";
  EXPECT_EQ(TextOf(blocks[1]), "plain {{document_note}} <i>");
  EXPECT_EQ(CountTag(blocks[0], "b"), 0);
  EXPECT_EQ(CountTag(blocks[1], "i"), 0);

  ui::Element* bold = blocks[0]->QuerySelector(".document-bold");
  ASSERT_NE(bold, nullptr);
  EXPECT_EQ(TextOf(bold), "<b>bold</b>");
  EXPECT_EQ(bold->GetComputedValues().font_weight(), ui::Style::FontWeight::Bold);
  ui::Element* code = blocks[0]->QuerySelector(".document-code");
  ASSERT_NE(code, nullptr);
  EXPECT_EQ(TextOf(code), "code");
  EXPECT_GT(code->GetComputedValues().background_color().alpha, 0) << "code on a fill";
}

TEST_F(DocumentMarkupPageTest, ATablesCellsSitInAGridAndAWideTableScrollsInsideItsBlock) {
  DocumentModel::Row table{"table", "", "Stop | Time\nA | 9:00"};
  table.table = {{{"Stop", {}, true}, {"Time", {}, true}}, {{"A"}, {"9:00"}}};
  DocumentModel::Row wide{"table", "", "wide"};
  wide.table.emplace_back();
  for (int column = 0; column < 8; ++column) {
    wide.table.back().push_back({"column" + std::to_string(column) + "withnospaceinit"});
  }
  model.Show({table, wide, {"p", "", "after"}}, "");
  Load();
  const std::vector<ui::Element*> blocks = Blocks();
  ASSERT_EQ(blocks.size(), 3u);
  EXPECT_TRUE(blocks[0]->IsClassSet("document-block--table"));

  ui::ElementList cells;
  blocks[0]->GetElementsByClassName(cells, "document-cell");
  ASSERT_EQ(cells.size(), 4u);
  const auto at = [](ui::Element* cell) { return cell->GetAbsoluteOffset(ui::BoxArea::Border); };
  EXPECT_GT(at(cells[1]).x, at(cells[0]).x + 10.f) << "a row's cells side by side";
  EXPECT_FLOAT_EQ(at(cells[1]).y, at(cells[0]).y);
  EXPECT_GT(at(cells[2]).y, at(cells[0]).y) << "rows one under another";
  EXPECT_FLOAT_EQ(at(cells[2]).x, at(cells[0]).x) << "columns line up";
  EXPECT_FLOAT_EQ(at(cells[3]).x, at(cells[1]).x);
  EXPECT_EQ(cells[0]->GetComputedValues().font_weight(), ui::Style::FontWeight::Bold) << "a header cell";
  EXPECT_NE(cells[2]->GetComputedValues().font_weight(), ui::Style::FontWeight::Bold);

  ui::Element* rich = blocks[1]->QuerySelector(".document-rich");
  ASSERT_NE(rich, nullptr);
  EXPECT_GT(rich->GetScrollWidth(), rich->GetClientWidth() + 50.f) << "the wide table scrolls inside its block";
  EXPECT_LE(page->GetScrollWidth(), page->GetClientWidth() + 0.5f) << "the page does not scroll sideways";
  EXPECT_GT(at(blocks[2]).y, at(blocks[1]).y + blocks[1]->GetBox().GetSize().y - 0.5f) << "the next block below it";
}

TEST_F(DocumentMarkupPageTest, AFigureWiderThanThePageIsDrawnNarrowerWithItsShapeKept) {
  DocumentModel::Row figure{"figure", "", "Label {{document_note}}"};
  figure.figure = {"0 0 600 200", "", 600, 200, {}};
  figure.figure.nodes = {{"g", 0, {}, {}},
                         {"rect", 1, {{"width", "600"}, {"height", "200"}, {"fill", "#0f0"}}, {}},
                         {"text", 1, {{"x", "10"}, {"y", "20"}}, {}},
                         {{}, 2, {}, "Label {{document_note}}"}};
  model.Show({figure, {"p", "", "after"}}, "the note");
  Load();
  const std::vector<ui::Element*> blocks = Blocks();
  ASSERT_EQ(blocks.size(), 2u);
  EXPECT_TRUE(blocks[0]->IsClassSet("document-block--figure"));
  ui::Element* svg = blocks[0]->QuerySelector(".document-figure");
  ASSERT_NE(svg, nullptr);
  EXPECT_EQ(svg->GetTagName(), "svg");
  const ui::Vector2f size = svg->GetBox().GetSize();
  EXPECT_LE(size.x, page->GetClientWidth() + 0.5f) << "no wider than the page";
  EXPECT_GT(size.x, 200.f);
  EXPECT_NEAR(size.y, size.x / 3, 1.f) << "its shape kept";
  EXPECT_EQ(svg->GetComputedValues().image_color(), ui::Colourb(255, 255, 255)) << "untinted, unlike an icon";
  EXPECT_EQ(svg->GetComputedValues().background_color().alpha, 255) << "on paper";
  EXPECT_EQ(TextOf(blocks[0]), "") << "the figure's text is drawn by the figure, never bound";
  EXPECT_EQ(CountTag(blocks[0], "rect"), 0) << "the figure's elements are the renderer's, not the page's";
  EXPECT_EQ(CountTag(blocks[0], "text"), 0);
  const auto at = [](ui::Element* element) { return element->GetAbsoluteOffset(ui::BoxArea::Border); };
  EXPECT_GE(at(blocks[1]).y, at(svg).y + size.y - 0.5f) << "the next block below it";
}

} // namespace
} // namespace pp::dude::view
