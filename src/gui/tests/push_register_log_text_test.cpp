#include "gui/chat/PushRegisterLogText.h"

#include <gtest/gtest.h>

#include <string>

namespace pbr {
namespace {

TEST(PushRegisterLogTextTest, Success) {
  EXPECT_EQ(PushRegisterLogText(Roe<void>{}), "push register: ok or skipped");
}

TEST(PushRegisterLogTextTest, FailureWithAStatus) {
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error(7, "Device API failed with status 403"))),
            "push register: failed code=7 http=403");
}

TEST(PushRegisterLogTextTest, FailureWithoutAStatus) {
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error("Device API: the relay answered no binding_id"))),
            "push register: failed code=-1 http=-");
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error(3, "status unknown"))), "push register: failed code=3 http=-");
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error(3, "status 40312"))), "push register: failed code=3 http=-")
      << "not an HTTP status";
}

// The error's text never reaches the log: it may carry an address, a token or a device id.
TEST(PushRegisterLogTextTest, TheMessageTextIsNeverWritten) {
  const std::string message =
      "Device API failed with status 500 at https://relay.example.org/v1/devices/"
      "dev-77aa?token=3f9c2b7e8d1a4c6b9e0f token=a1b2c3d4e5f60718293a4b5c6d7e8f90";
  const std::string text = PushRegisterLogText(Roe<void>(Error(12, message)));
  EXPECT_EQ(text, "push register: failed code=12 http=500");
  for (const char* secret : {"https", "relay.example.org", "dev-77aa", "token", "3f9c2b7e8d1a4c6b9e0f",
                             "a1b2c3d4e5f60718293a4b5c6d7e8f90", "Device API"}) {
    EXPECT_EQ(text.find(secret), std::string::npos) << secret;
  }
}

} // namespace
} // namespace pbr
