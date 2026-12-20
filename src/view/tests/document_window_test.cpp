#include "view/document/DocumentModel.h"
#include "view/document/DocumentWindow.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace pp::dude::view {
namespace {

// Every block is 100 dp tall in these tests: the space above block `b` when the window starts at it is 100 * b.
std::optional<float> Measured(const size_t block) {
  return 100.f * static_cast<float>(block);
}

std::optional<float> NotLaidOut(size_t /*block*/) {
  return std::nullopt;
}

TEST(DocumentWindowTest, ChunksEndAtTheirTextOrTheirBlockCount) {
  DocumentWindow window;
  // A 20 KiB page, then 120 short blocks: chunks [0,1) [1,51) [51,101) [101,121).
  std::vector<size_t> sizes = {20 * 1024};
  sizes.resize(121, 10);
  window.Reset(sizes);
  EXPECT_EQ(window.Begin(), 0u);
  EXPECT_EQ(window.End(), 51u); // the first two chunks
  EXPECT_TRUE(window.MoreBelow());
  EXPECT_FALSE(window.MoreAbove());
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.End(), 101u);
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.End(), 121u);
  EXPECT_FALSE(window.MoreBelow());
  EXPECT_FALSE(window.GrowDown(Measured));
  EXPECT_EQ(window.Begin(), 0u); // four chunks: all of it, nothing left above
}

TEST(DocumentWindowTest, AShortDocumentIsDrawnWhole) {
  DocumentWindow window;
  window.Reset({10, 20, 30});
  EXPECT_EQ(window.Begin(), 0u);
  EXPECT_EQ(window.End(), 3u);
  EXPECT_FALSE(window.MoreBelow());
  EXPECT_FALSE(window.MoreAbove());

  window.Reset({});
  EXPECT_EQ(window.End(), 0u);
  EXPECT_FALSE(window.GrowDown(Measured));
  EXPECT_FALSE(window.GrowUp());
}

TEST(DocumentWindowTest, AFullWindowLeavesItsFirstChunkAboveAsASpace) {
  DocumentWindow window;
  window.Reset(std::vector<size_t>(500, 1)); // ten chunks of 50 blocks
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.End(), 200u); // four chunks: full
  EXPECT_EQ(window.TopSpace(), 0.f);

  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.Begin(), 50u);
  EXPECT_EQ(window.End(), 250u);
  EXPECT_EQ(window.TopSpace(), 5000.f);
  EXPECT_TRUE(window.MoreAbove());

  // Back up: the chunk above takes its space's place, and the last one goes.
  EXPECT_TRUE(window.GrowUp());
  EXPECT_EQ(window.Begin(), 0u);
  EXPECT_EQ(window.End(), 200u);
  EXPECT_EQ(window.TopSpace(), 0.f);
  EXPECT_FALSE(window.GrowUp());

  // Down again past where it was: each space measured when its chunk went.
  for (int i = 0; i < 6; ++i) {
    EXPECT_TRUE(window.GrowDown(Measured));
  }
  EXPECT_EQ(window.Begin(), 300u);
  EXPECT_EQ(window.End(), 500u);
  EXPECT_EQ(window.TopSpace(), 30000.f);
  EXPECT_TRUE(window.GrowUp());
  EXPECT_EQ(window.Begin(), 250u);
  EXPECT_EQ(window.End(), 450u);
  EXPECT_EQ(window.TopSpace(), 25000.f);
}

TEST(DocumentWindowTest, WithNoMeasureTheChunkStaysUntilOneComes) {
  DocumentWindow window;
  window.Reset(std::vector<size_t>(500, 1));
  window.GrowDown(Measured);
  window.GrowDown(Measured);
  EXPECT_TRUE(window.GrowDown(NotLaidOut));
  EXPECT_EQ(window.Begin(), 0u); // five chunks for now
  EXPECT_EQ(window.End(), 250u);
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.Begin(), 50u); // one chunk goes per step
  EXPECT_EQ(window.End(), 300u);
  EXPECT_TRUE(window.GrowDown(Measured));
  EXPECT_EQ(window.Begin(), 100u);
  EXPECT_EQ(window.End(), 350u);
  EXPECT_EQ(window.TopSpace(), 10000.f);
  // Up: back to four chunks.
  EXPECT_TRUE(window.GrowUp());
  EXPECT_EQ(window.Begin(), 50u);
  EXPECT_EQ(window.End(), 250u);
}

std::vector<DocumentModel::Row> Pages(const size_t count) {
  std::vector<DocumentModel::Row> rows;
  for (size_t i = 0; i < count; ++i) {
    rows.push_back({"lines", "", ("page " + std::to_string(i)).c_str()});
  }
  return rows;
}

TEST(DocumentModelWindowTest, TheModelDrawsTheWindowAndMovesItNearEitherEnd) {
  DocumentModel model;
  model.Show(Pages(500), "");
  EXPECT_EQ(model.total_rows(), 500u);
  ASSERT_EQ(model.rows().size(), 100u);
  EXPECT_EQ(model.rows().front().text, "page 0");
  EXPECT_EQ(model.top_space(), "0.00px");

  // 100 rows of 100 dp drawn in an 800 dp viewport: far from the bottom, nothing moves.
  EXPECT_FALSE(model.Scrolled(1000.f, 10000.f, 800.f, Measured));
  // A viewport from the bottom: the next chunk.
  EXPECT_TRUE(model.Scrolled(8500.f, 10000.f, 800.f, Measured));
  EXPECT_EQ(model.rows().size(), 150u);
  EXPECT_TRUE(model.Scrolled(14200.f, 15000.f, 800.f, Measured));
  EXPECT_TRUE(model.Scrolled(19200.f, 20000.f, 800.f, Measured));
  EXPECT_EQ(model.first_row(), 50u);
  ASSERT_EQ(model.rows().size(), 200u);
  EXPECT_EQ(model.rows().front().text, "page 50");
  EXPECT_EQ(model.top_space(), "5000.00px");

  // Scrolled back to a viewport below the space: the chunk above again.
  EXPECT_FALSE(model.Scrolled(6000.f, 25000.f, 800.f, Measured));
  EXPECT_TRUE(model.Scrolled(5700.f, 25000.f, 800.f, Measured));
  EXPECT_EQ(model.first_row(), 0u);
  EXPECT_EQ(model.top_space(), "0.00px");

  // Not laid out: nothing.
  EXPECT_FALSE(model.Scrolled(0.f, 0.f, 0.f, Measured));
}

// A table's cells count in the window's chunks (kTableCellBytes each, an empty one too): 200 tables of 256 empty
// cells, one byte of text each, put at most a few thousand cells on the page, not 51200.
TEST(DocumentModelWindowTest, ATablesCellsCountInTheWindow) {
  std::vector<DocumentModel::Row> rows;
  for (int k = 0; k < 200; ++k) {
    DocumentModel::Row row{"table", "", "x"};
    for (int r = 0; r < 4; ++r) {
      row.table.emplace_back(64);
    }
    rows.push_back(std::move(row));
  }
  DocumentModel model;
  model.Show(rows, "");
  const auto drawn = [&model]() {
    size_t cells = 0;
    for (const DocumentModel::Row& row : model.rows()) {
      for (const std::vector<TableCell>& cells_of_row : row.table) {
        cells += cells_of_row.size();
      }
    }
    return cells;
  };
  // A chunk ends once it holds kDocumentChunkBytes: two such tables (16 KiB and a byte), so 512 cells.
  const size_t most = kDocumentWindowChunks * 2 * 256;
  EXPECT_LE(drawn(), kDocumentFirstChunks * 2 * 256);
  float height = 10000.f;
  for (int step = 0; step < 20; ++step) {
    model.Scrolled(height - 800.f, height, 800.f, Measured);
    height += 5000.f;
    EXPECT_LE(drawn(), most);
  }
  EXPECT_GT(model.first_row(), 0u) << "the window moved down";
}

TEST(DocumentModelWindowTest, TheSameRowsKeepTheWindowAndOthersStartAtTheTop) {
  DocumentModel model;
  model.Show(Pages(500), "");
  model.Scrolled(8500.f, 10000.f, 800.f, Measured);
  model.Scrolled(14200.f, 15000.f, 800.f, Measured);
  model.Scrolled(19200.f, 20000.f, 800.f, Measured);
  ASSERT_EQ(model.first_row(), 50u);

  model.Show(Pages(500), ""); // the page back on top
  EXPECT_EQ(model.first_row(), 50u);
  EXPECT_EQ(model.rows().size(), 200u);

  model.Show(Pages(400), ""); // another document
  EXPECT_EQ(model.first_row(), 0u);
  EXPECT_EQ(model.rows().size(), 100u);
  EXPECT_EQ(model.top_space(), "0.00px");

  model.Show({}, "Empty");
  EXPECT_TRUE(model.rows().empty());
  EXPECT_EQ(model.note(), "Empty");
}

} // namespace
} // namespace pp::dude::view
