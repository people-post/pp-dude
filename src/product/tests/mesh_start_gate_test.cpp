// The mesh held while the identity is not registered (DEV/DESIGN-register-later.md): a bring-up asked for while it
// is closed is handed back once when it opens.
#include "product/MeshStartGate.h"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>
#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

TEST(MeshStartGateTest, OpenByDefaultARequestRunsAtOnce) {
  MeshStartGate gate;
  EXPECT_TRUE(gate.Allowed());
  EXPECT_TRUE(gate.RequestBringUp());
  EXPECT_FALSE(gate.Held());
  EXPECT_FALSE(gate.SetAllowed(true)) << "nothing was held";
}

TEST(MeshStartGateTest, AClosedGateHoldsTheRequestAndHandsItBackOnce) {
  MeshStartGate gate;
  EXPECT_FALSE(gate.SetAllowed(false));
  EXPECT_FALSE(gate.RequestBringUp());
  EXPECT_FALSE(gate.RequestBringUp()) << "asked again: still one held request";
  EXPECT_TRUE(gate.Held());
  EXPECT_TRUE(gate.SetAllowed(true)) << "opening hands it back";
  EXPECT_FALSE(gate.SetAllowed(true)) << "once";
  EXPECT_TRUE(gate.RequestBringUp());
}

TEST(MeshStartGateTest, AHeldRequestIsForgottenWithItsMessaging) {
  MeshStartGate gate;
  gate.SetAllowed(false);
  EXPECT_FALSE(gate.RequestBringUp());
  gate.Forget();
  EXPECT_FALSE(gate.SetAllowed(true)) << "nothing to run for a profile that went";
}

// Opened on one thread while another asks: exactly one of them runs the bring-up.
TEST(MeshStartGateTest, OpeningRacingARequestRunsTheBringUpExactlyOnce) {
  for (int round = 0; round < 200; ++round) {
    MeshStartGate gate;
    gate.SetAllowed(false);
    std::atomic<int> runs{0};
    std::thread asker([&] {
      if (gate.RequestBringUp()) {
        ++runs;
      }
    });
    std::thread opener([&] {
      if (gate.SetAllowed(true)) {
        ++runs;
      }
    });
    asker.join();
    opener.join();
    ASSERT_EQ(runs.load(), 1) << "round " << round;
  }
}

} // namespace
} // namespace pp::dude::product
