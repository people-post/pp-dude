#include "platform/PowerMonitor.h"

#include <gtest/gtest.h>

#include <vector>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

// The OS's low-power mode (traffic-classes TC013): the first state, then only changes; nothing after Stop.
TEST(PowerMonitorTest, TheFirstStateThenOnlyChangesReachTheListener) {
  PowerMonitor monitor(/*with_os_backend=*/false);
  std::vector<bool> heard;
  EXPECT_FALSE(monitor.Start([&heard](const bool low_power) { heard.push_back(low_power); }))
      << "no OS backend in this monitor";
  monitor.OnLowPower(false);
  monitor.OnLowPower(false);
  monitor.OnLowPower(true);
  monitor.OnLowPower(true);
  monitor.OnLowPower(false);
  EXPECT_EQ(heard, (std::vector<bool>{false, true, false}));
  EXPECT_FALSE(monitor.LowPower());
  monitor.Stop();
  monitor.OnLowPower(true);
  EXPECT_EQ(heard.size(), 3u) << "stopped: nothing more";
}

} // namespace
} // namespace pp::dude::platform
