#include "present/chat/PushRegisterLogText.h"

#include <gtest/gtest.h>

#include <string>

namespace pp::dude::present {
namespace {

std::string Failed(const int32_t code, const std::string& message) {
  return PushRegisterLogText(Roe<void>(Error(code, message)));
}

TEST(PushRegisterLogTextTest, Success) {
  EXPECT_EQ(PushRegisterLogText(Roe<void>{}), "push register: ok or skipped");
}

// The libraries' known texts, compared whole.
TEST(PushRegisterLogTextTest, EachKnownReasonHasItsWord) {
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error("APNs token not available yet"))),
            "push register: failed reason=no_token code=-1 http=-");
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error("Account not registered on the relay"))),
            "push register: failed reason=not_registered code=-1 http=-");
  EXPECT_EQ(PushRegisterLogText(Roe<void>(Error("Push tokens not supported on this platform"))),
            "push register: failed reason=unsupported code=-1 http=-");
  EXPECT_EQ(Failed(7, "Device API failed with status 403"), "push register: failed reason=http code=7 http=403");
  EXPECT_EQ(Failed(-1, "Device API: the relay answered no binding_id"),
            "push register: failed reason=other code=-1 http=-");
}

// Equality only: a known text inside a longer one is not that reason.
TEST(PushRegisterLogTextTest, APartOfAKnownTextIsOther) {
  EXPECT_EQ(Failed(1, "APNs token not available yet (retry)"), "push register: failed reason=other code=1 http=-");
  EXPECT_EQ(Failed(1, "relay: Account not registered on the relay"),
            "push register: failed reason=other code=1 http=-");
  EXPECT_EQ(Failed(1, "push tokens not supported on this platform"), "push register: failed reason=other code=1 http=-")
      << "case counts";
}

TEST(PushRegisterLogTextTest, OnlyAStatusThatEndsTheTextIsHttp) {
  EXPECT_EQ(Failed(3, "status unknown"), "push register: failed reason=other code=3 http=-");
  EXPECT_EQ(Failed(3, "Device API failed with status 40312"), "push register: failed reason=other code=3 http=-")
      << "not an HTTP status";
  EXPECT_EQ(Failed(3, "Device API failed with status "), "push register: failed reason=other code=3 http=-");
  EXPECT_EQ(Failed(3, "failed with status 5"), "push register: failed reason=other code=3 http=-")
      << "the space before failed is part of the pattern";
  EXPECT_EQ(Failed(3, "x failed with status 5"), "push register: failed reason=http code=3 http=5");
}

// The error's text never reaches the log: it may carry an address, a token or a device id.
TEST(PushRegisterLogTextTest, TheMessageTextIsNeverWritten) {
  const char* secrets[] = {"https",     "relay.example.org",    "dev-77aa",
                           "token",     "3f9c2b7e8d1a4c6b9e0f", "a1b2c3d4e5f60718293a4b5c6d7e8f90",
                           "Device API"};
  const std::string trailing = Failed(12,
                                      "Device API failed with status 500 at https://relay.example.org/v1/devices/"
                                      "dev-77aa?token=3f9c2b7e8d1a4c6b9e0f token=a1b2c3d4e5f60718293a4b5c6d7e8f90");
  EXPECT_EQ(trailing, "push register: failed reason=other code=12 http=-");
  const std::string leading = Failed(12,
                                     "https://relay.example.org/v1/devices/dev-77aa?token=3f9c2b7e8d1a4c6b9e0f "
                                     "token=a1b2c3d4e5f60718293a4b5c6d7e8f90 Device API failed with status 500");
  EXPECT_EQ(leading, "push register: failed reason=http code=12 http=500");
  for (const char* secret : secrets) {
    EXPECT_EQ(trailing.find(secret), std::string::npos) << secret;
    EXPECT_EQ(leading.find(secret), std::string::npos) << secret;
  }
}

} // namespace
} // namespace pp::dude::present
