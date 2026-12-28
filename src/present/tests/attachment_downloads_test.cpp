// A received attachment's download card as its own part (AttachmentDownloads), driven through a fake host with no
// messaging: its taps ask nothing and post no draw, and with the chat not shown (or no document) progress and the
// after-layout redraw draw nothing. (The cards drawn on a real document: DownloadRingTest; the wiring:
// DownloadRingWiring.)
#include "present/chat/AttachmentDownloads.h"

#include <gtest/gtest.h>

#include <map>
#include <string>

namespace pp::dude::present {
namespace {

class FakeDownloadsHost : public AttachmentDownloadsHost {
public:
  ConversationsFacade* Facade() const override { return nullptr; }
  const MessagingParts& Parts() const override { return parts_; }
  MessagingParts parts_; // none: messaging is not up
  bool MessagingIsReady() const override { return true; }
  const std::string& ActiveThreadId() const override { return thread; }
  ui::Element* ShownChatRoot() const override {
    ++root_reads;
    return nullptr;
  }

  std::string thread = "chat-1";
  mutable int root_reads = 0;
};

TEST(AttachmentDownloadsTest, WithNoMessagingItsTapsDoNothing) {
  FakeDownloadsHost host;
  AttachmentDownloads downloads(host);
  downloads.Download("m1");
  downloads.Cancel("m1");
  downloads.Retry("m1");
  downloads.AskForFile("m1");
  downloads.Download("");
  EXPECT_EQ(host.root_reads, 0) << "no card is noted, so no draw is posted";
}

TEST(AttachmentDownloadsTest, NotShownProgressAndTheRedrawDrawNothing) {
  FakeDownloadsHost host;
  AttachmentDownloads downloads(host);
  downloads.DrawProgress({{"key-1", 40}});
  EXPECT_EQ(host.root_reads, 1) << "asked where to draw, and told nowhere";
  downloads.FullSyncDone();
  downloads.AfterLayout(nullptr);
}

} // namespace
} // namespace pp::dude::present
