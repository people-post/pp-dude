// An action card's markup (node-screens ND004, DESIGN § 5.4): one card for a group's, a node's and a payment's, told
// apart by a kind class; a node's and a payment's carry a glyph and a status line in its tone, a group's keeps its look.
#include "view/chat/TranscriptMarkup.h"

#include <gtest/gtest.h>

#include <string>

namespace pp::dude::view {
namespace {

TranscriptActionCard Card(CardGlyph glyph) {
  TranscriptActionCard card;
  card.message_id = "m1";
  card.glyph = glyph;
  card.title = "Tom's node";
  card.body = "Tom invites you to use his node.";
  card.status_line = "Invited · until 2027-01-03";
  card.tone = StatusTone::Attention;
  card.action_labels = {"Join", "Not now"};
  return card;
}

bool Has(const std::string& rml, const std::string& part) {
  return rml.find(part) != std::string::npos;
}

TEST(TranscriptActionCardTest, ANodeCardHasItsGlyphAndItsStatusInItsTone) {
  const std::string rml = TranscriptBodyRml(Card(CardGlyph::Node));
  EXPECT_TRUE(Has(rml, "chat-card chat-group-invite chat-action-card chat-action-card--node\"")) << rml;
  EXPECT_TRUE(Has(rml, "src=\"../icons/v2/server-fill.svg\"")) << rml;
  EXPECT_TRUE(Has(rml, "<p class=\"text chat-action-card-status tone-attention\">Invited · until 2027-01-03</p>"))
      << rml;
  EXPECT_TRUE(Has(rml, "Join")) << rml;
}

TEST(TranscriptActionCardTest, APaymentCardHasTheCardGlyphAndOursIsMarked) {
  TranscriptActionCard card = Card(CardGlyph::Pay);
  card.ours = true;
  card.tone = StatusTone::Ok;
  const std::string rml = TranscriptBodyRml(card);
  EXPECT_TRUE(Has(rml, "chat-action-card--pay chat-action-card--ours\"")) << rml;
  EXPECT_TRUE(Has(rml, "src=\"../icons/v2/creditcard-fill.svg\"")) << rml;
  EXPECT_TRUE(Has(rml, "chat-action-card-status tone-ok")) << rml;
}

TEST(TranscriptActionCardTest, AGroupCardKeepsItsPlainHeadingAndMutedLine) {
  const std::string rml = TranscriptBodyRml(Card(CardGlyph::Group));
  EXPECT_TRUE(Has(rml, "chat-action-card chat-action-card--group\"")) << rml;
  EXPECT_FALSE(Has(rml, "chat-action-card-glyph")) << rml;
  EXPECT_FALSE(Has(rml, "tone-")) << "a member count is no status: " << rml;
  EXPECT_TRUE(Has(rml, "<p class=\"text muted\">Invited · until 2027-01-03</p>")) << rml;
}

TEST(TranscriptActionCardTest, NoStatusLineNoLine) {
  TranscriptActionCard card = Card(CardGlyph::Node);
  card.status_line.reset();
  EXPECT_FALSE(Has(TranscriptBodyRml(card), "chat-action-card-status"));
}

// A system line of several lines (a group's lost-changes line) breaks inside its one pill, each line escaped, and only
// between the lines it was given: a line break inside one is left to RML, which folds it into a space.
TEST(TranscriptActionCardTest, ASystemLineBreaksOnlyBetweenTheLinesItIsGiven) {
  EXPECT_EQ(
      SystemLineRml("Some of your changes aren't in the group", {"You added <Ann>, who isn't in the group now."}),
      "<div class=\"chat-system-line muted\"><p>Some of your changes aren't in the group<br/>You added &lt;Ann&gt;, "
      "who isn't in the group now.</p></div>");
  EXPECT_EQ(SystemLineRml("Member left"), "<div class=\"chat-system-line muted\"><p>Member left</p></div>");
  EXPECT_EQ(SystemLineRml("Ann\nYou removed Bob"),
            "<div class=\"chat-system-line muted\"><p>Ann\nYou removed Bob</p></div>")
      << "a line break in the text is no <br/>";
}

} // namespace
} // namespace pp::dude::view
