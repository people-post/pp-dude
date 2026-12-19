// pp-cpp-comms V070 4: the call stack asks whether a leg's PeerId is one of this account's devices (never the callee's
// arrival). The app answers from the account's device list as kept; with no list it fails closed.
#include "product/CallsParticipant.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

namespace pp::dude::product {
namespace {

TEST(OwnAccountDeviceTest, APeerIdOnTheAccountsDeviceListIsOursAndAnyOtherIsNot) {
  const std::optional<std::vector<std::string>> devices = std::vector<std::string>{"peer-phone", "peer-laptop"};
  EXPECT_TRUE(OwnAccountDeviceOrUnknown(devices, "peer-laptop"));
  EXPECT_FALSE(OwnAccountDeviceOrUnknown(devices, "peer-callee")) << "the callee's arrival";
}

TEST(OwnAccountDeviceTest, NoDeviceListFailsClosedSoTheCallAcceptDecides) {
  EXPECT_TRUE(OwnAccountDeviceOrUnknown(std::nullopt, "peer-callee")) << "not known: no leg is an arrival";
  EXPECT_FALSE(OwnAccountDeviceOrUnknown(std::vector<std::string>{}, "peer-callee")) << "known, empty: not ours";
}

} // namespace
} // namespace pp::dude::product
