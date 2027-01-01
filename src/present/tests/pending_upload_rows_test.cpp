// An uploading picture's bubble gives way to its real row only when that row is one this device sent: a copy of our
// message from another of our devices carries that device's clock, and no time of its decides what is drawn (OT003).
#include "present/chat/PendingUploadRows.h"

#include "common/Utilities.h"

#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>
#include "present/types/Names.h"

namespace pp::dude::present {
namespace {

constexpr const char* kThread = "thread-1";

TranscriptRow OurPicture(const std::string& id, const int64_t at, std::optional<std::string> device) {
  TranscriptRow row;
  row.message.id = id;
  row.message.thread_id = kThread;
  row.message.sender_contact_id = kLocalSelfContactId;
  row.message.content_type = ChatContentType::Attachment;
  row.message.timestamp = at;
  row.message.delivery = MessageDelivery::Relayed;
  row.message.sender_device = std::move(device);
  return row;
}

TEST(PendingUploadRowsTest, OnlyARowThisDeviceSentTakesAnUploadsPlace) {
  PendingUploadRows uploads;
  ASSERT_TRUE(uploads.Apply(PendingUploadStep{.next = StartPendingUpload(1, kThread, std::nullopt)}));
  const int64_t ahead = util::NowUnixMs() + 60'000;

  (void)uploads.Render({OurPicture("from-the-laptop", ahead, "peer-laptop")}, TranscriptFacts{}, std::nullopt, kThread,
                       /*at_tip=*/true);
  EXPECT_EQ(uploads.Rows().size(), 1u) << "another device's copy, whatever its time, leaves the bubble drawn";

  (void)uploads.Render({OurPicture("ours", ahead, std::nullopt)}, TranscriptFacts{}, std::nullopt, kThread,
                       /*at_tip=*/true);
  EXPECT_TRUE(uploads.Rows().empty()) << "the row this device sent takes the bubble's place";
}

} // namespace
} // namespace pp::dude::present
