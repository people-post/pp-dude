// The screens' tests read the app's views, styles and catalogs from the source tree's assets, whatever the build. The
// app's own asset locator asks the path provider, and a packaged build's provider points into the installed app (on
// macOS PP.app/Contents/Resources/assets, beside the executable on Windows, share/ on Linux): a test binary has none
// of those, so every test starts on the source tree's. A test that sets its own locator still does (its SetUp runs
// after this), and one that resets it to the default gets the source tree's again at the next test.
#include "platform/IAssetLocator.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace pp::dude::platform {
namespace {

class SourceAssetLocator : public IAssetLocator {
public:
  std::string Resolve(const std::string& relative) const override {
    return (std::filesystem::path(PP_BROWSER_ASSETS_DIR) / relative).lexically_normal().string();
  }
};

class SourceAssetsAtEachTest : public ::testing::EmptyTestEventListener {
public:
  void OnTestStart(const ::testing::TestInfo& /*test*/) override { IAssetLocator::SetInstance(&locator_); }
  void OnTestEnd(const ::testing::TestInfo& /*test*/) override { IAssetLocator::SetInstance(nullptr); }

private:
  SourceAssetLocator locator_;
};

// gtest owns a listener it is given; added before main runs the tests.
[[maybe_unused]] const bool kRegistered = [] {
  ::testing::UnitTest::GetInstance()->listeners().Append(new SourceAssetsAtEachTest());
  return true;
}();

} // namespace
} // namespace pp::dude::platform
