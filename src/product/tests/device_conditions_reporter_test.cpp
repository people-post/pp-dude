#include "product/DeviceConditionsReporter.h"

#include <gtest/gtest.h>

#include <vector>
#include "product/types/Names.h"

namespace pp::dude::product {
namespace {

// pp-specs traffic-classes TC013: each input from its own source; the mesh hears the whole conditions once per change.
TEST(DeviceConditionsReporterTest, TheMeshHearsTheWholeConditionsOncePerChange) {
  std::vector<mesh::MeshDeviceConditions> told;
  DeviceConditionsReporter reporter([&told](const mesh::MeshDeviceConditions& c) { told.push_back(c); });
  reporter.OnLifecycle(/*background=*/false, /*stay_connected=*/false);
  ASSERT_EQ(told.size(), 1u) << "the first report is told, even with nothing on";
  reporter.OnMetered(true);
  reporter.OnMetered(true); // the same again: nothing new
  reporter.OnLowPower(true);
  reporter.OnLifecycle(true, true);
  ASSERT_EQ(told.size(), 4u);
  EXPECT_EQ(told.back(), (mesh::MeshDeviceConditions{
                             .metered = true, .low_power = true, .background = true, .stay_connected = true}));
  reporter.OnMetered(false);
  EXPECT_FALSE(told.back().metered);
  EXPECT_TRUE(told.back().low_power) << "the other inputs are kept";
  EXPECT_EQ(reporter.Conditions(), told.back());
}

} // namespace
} // namespace pp::dude::product
