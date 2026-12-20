#include "platform/ui/FrameDrawPolicy.h"

#include <gtest/gtest.h>

#include <limits>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

TEST(FrameDrawPolicyTest, PhonesDrawOnlyInTheForeground) {
  EXPECT_TRUE(ShouldDrawFrame(/*is_mobile=*/true, /*is_foreground=*/true));
  EXPECT_FALSE(ShouldDrawFrame(/*is_mobile=*/true, /*is_foreground=*/false));
}

TEST(FrameDrawPolicyTest, DesktopsAlwaysDraw) {
  EXPECT_TRUE(ShouldDrawFrame(/*is_mobile=*/false, /*is_foreground=*/true));
  EXPECT_TRUE(ShouldDrawFrame(/*is_mobile=*/false, /*is_foreground=*/false));
}

TEST(FrameDrawPolicyTest, AHiddenWindowDoesNotDrawOnAnyPlatformAndAShownOneDoesAtOnce) {
  EXPECT_FALSE(ShouldDrawFrame(/*is_mobile=*/false, /*is_foreground=*/true, /*window_hidden=*/true));
  EXPECT_FALSE(ShouldDrawFrame(/*is_mobile=*/true, /*is_foreground=*/true, /*window_hidden=*/true));
  EXPECT_TRUE(ShouldDrawFrame(/*is_mobile=*/false, /*is_foreground=*/false, /*window_hidden=*/false));
}

// A drawn frame waits until the screen's next update, at most the longest wait.
TEST(FrameDrawPolicyTest, ADrawnFrameWaitsForTheScreensNextUpdate) {
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/true, 0.0, 2.0), 0.0);
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/true, 0.25, 2.0), 0.25);
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/true, 9.0, 2.0), 2.0);
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/true, -1.0, 2.0), 0.0);
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/true, std::numeric_limits<double>::infinity(), 2.0), 2.0);
}

// A frame that is not drawn (a phone in the background, in a call whose screen changes every frame) waits the longest:
// the loop no longer runs flat out for a screen nobody sees.
TEST(FrameDrawPolicyTest, AFrameNotDrawnWaitsTheLongestWhateverTheScreenAsks) {
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/false, 0.0, 2.0), 2.0);
  EXPECT_DOUBLE_EQ(FrameWaitSec(/*draws=*/false, 0.25, 2.0), 2.0);
}

} // namespace
} // namespace pp::dude::platform
