#include "platform/ui/FrameDrawPolicy.h"

#include <gtest/gtest.h>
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

} // namespace
} // namespace pp::dude::platform
