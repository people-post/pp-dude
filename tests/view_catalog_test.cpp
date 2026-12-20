#include "view/ViewCatalog.h"

#include "platform/IAssetLocator.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <algorithm>
#include <string>
#include <vector>

namespace {

class TempAssetLocator : public pbr::IAssetLocator {
public:
  explicit TempAssetLocator(std::filesystem::path root) : root_(std::move(root)) {}

  std::string Resolve(const std::string& relative) const override { return (root_ / relative).string(); }

private:
  std::filesystem::path root_;
};

class ViewCatalogTest : public ::testing::Test {
protected:
  void SetUp() override {
    // One directory per test: ctest -j runs these tests in parallel processes.
    root_ = std::filesystem::temp_directory_path() / (std::string("pp-browser-view-catalog-test-") +
                                                      ::testing::UnitTest::GetInstance()->current_test_info()->name());
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
    std::filesystem::create_directories(root_ / "views", ec);
    locator_ = std::make_unique<TempAssetLocator>(root_);
    pbr::IAssetLocator::SetInstance(locator_.get());
    pbr::ViewCatalog::ClearCache();
  }

  void TearDown() override {
    pbr::ViewCatalog::ClearCache();
    pbr::IAssetLocator::SetInstance(nullptr);
    std::error_code ec;
    std::filesystem::remove_all(root_, ec);
  }

  void WriteView(const std::string& relative, const std::string& contents) {
    const auto path = root_ / relative;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(out.is_open());
    out << contents;
  }

  std::filesystem::path root_;
  std::unique_ptr<TempAssetLocator> locator_;
};

} // namespace

TEST_F(ViewCatalogTest, LoadBodyCachesExpandedBody) {
  WriteView("views/frag.rml", "<span>frag</span>");
  WriteView("views/parent.rml", "<div>{{include:views/frag.rml}}</div>");

  const std::string first = pbr::ViewCatalog::LoadBody("views/parent.rml");
  EXPECT_EQ(first, "<div><span>frag</span></div>");

  WriteView("views/parent.rml", "<div>CHANGED</div>");
  WriteView("views/frag.rml", "<span>CHANGED</span>");
  const std::string second = pbr::ViewCatalog::LoadBody("views/parent.rml");
  EXPECT_EQ(second, first) << "second load should hit cache";
}

TEST_F(ViewCatalogTest, ClearCacheForcesReload) {
  WriteView("views/parent.rml", "<div>v1</div>");
  EXPECT_EQ(pbr::ViewCatalog::LoadBody("views/parent.rml"), "<div>v1</div>");

  WriteView("views/parent.rml", "<div>v2</div>");
  pbr::ViewCatalog::ClearCache();
  EXPECT_EQ(pbr::ViewCatalog::LoadBody("views/parent.rml"), "<div>v2</div>");
}

// The first-run wizard mounts ViewCatalog::LoadBody("onboarding"). The key was never registered,
// so the body came back empty and the wizard never appeared on a fresh install (Kenneth, 2026-10-13).
TEST_F(ViewCatalogTest, OnboardingIsAKnownView) {
  EXPECT_EQ(pbr::ViewCatalog::ResolvePath("onboarding"), "views/onboarding.rml");
  WriteView("views/onboarding.rml", "<div>wizard</div>");
  EXPECT_EQ(pbr::ViewCatalog::LoadBody("onboarding"), "<div>wizard</div>");
}

// The AI list, one view for the phone drawer and the split list column: ShellHost::MountAiDrawer loads it by key.
TEST_F(ViewCatalogTest, TheAiListIsAKnownView) {
  EXPECT_EQ(pbr::ViewCatalog::ResolvePath("ai_list"), "views/ai_list.rml");
}

// Every registered key points at a real file, and every file under assets/views is registered
// (includes use keys too). The first-run wizard shipped with its .rml present but no key, so
// LoadBody("onboarding") returned nothing and the wizard never appeared (2026-10-13).
TEST(ViewCatalogAssetsTest, KeysAndViewFilesMatch) {
  const std::filesystem::path assets(PP_BROWSER_ASSETS_DIR);
  ASSERT_TRUE(std::filesystem::is_directory(assets / "views")) << assets;

  std::vector<std::string> registered = pbr::ViewCatalog::KnownViewPaths();
  std::sort(registered.begin(), registered.end());
  for (const std::string& relative : registered) {
    EXPECT_TRUE(std::filesystem::is_regular_file(assets / relative)) << "registered key has no file: " << relative;
  }

  for (const auto& entry : std::filesystem::recursive_directory_iterator(assets / "views")) {
    if (!entry.is_regular_file() || entry.path().extension() != ".rml") {
      continue;
    }
    const std::string relative = std::filesystem::relative(entry.path(), assets).generic_string();
    EXPECT_TRUE(std::binary_search(registered.begin(), registered.end(), relative))
        << "view file has no key in ViewCatalog::KnownKeys: " << relative;
  }
}

// The recovery phrase's grid is a fragment the page view (settings_page, through settings_subpages) includes by key.
// Without the key the include expanded to nothing on a device: the page showed its lead and button and no cards
// (2026-11-19). The page tests inline the fragment themselves, so only the real catalog sees this.
TEST(ViewCatalogAssetsTest, TheRecoveryGridIsExpandedIntoThePageHost) {
  const std::filesystem::path assets(PP_BROWSER_ASSETS_DIR);
  pbr::ViewCatalog::ClearCache();
  pbr::IAssetLocator::SetInstance(nullptr);
  class AssetsLocator : public pbr::IAssetLocator {
  public:
    explicit AssetsLocator(std::filesystem::path root) : root_(std::move(root)) {}
    std::string Resolve(const std::string& relative) const override { return (root_ / relative).string(); }

  private:
    std::filesystem::path root_;
  } locator(assets);
  pbr::IAssetLocator::SetInstance(&locator);
  const std::string body = pbr::ViewCatalog::LoadBody("settings_page");
  EXPECT_NE(body.find("recovery-grid"), std::string::npos) << "the page host lost the recovery grid";
  EXPECT_EQ(body.find("{{include:"), std::string::npos) << "an include is left";
  pbr::ViewCatalog::ClearCache();
  pbr::IAssetLocator::SetInstance(nullptr);
}

// One view file per piece (adaptive-layout AL005): no view has a wide copy, and none is registered.
TEST(ViewCatalogKeyTest, NoViewHasAWideCopy) {
  for (const std::string& path : pbr::ViewCatalog::KnownViewPaths()) {
    EXPECT_EQ(path.find("_wide."), std::string::npos) << path;
  }
  for (const auto& entry :
       std::filesystem::directory_iterator(std::filesystem::path(PP_BROWSER_ASSETS_DIR) / "views")) {
    EXPECT_EQ(entry.path().filename().string().find("_wide."), std::string::npos) << entry.path();
  }
}

// A page's items in its stack's bar on phones are its `<key>_bar` view (projects/nav-stacks § 3); a page without items
// has none.
TEST(ViewCatalogBarTest, APagesBarIsItsBarViewWhenItHasOne) {
  EXPECT_EQ(pbr::ViewCatalog::BarKey("home"), "home_bar");
  EXPECT_EQ(pbr::ViewCatalog::BarKey("sidebar"), "sidebar_bar");
  EXPECT_EQ(pbr::ViewCatalog::BarKey("contacts"), "contacts_bar");
  EXPECT_EQ(pbr::ViewCatalog::BarKey("settings_page"), "settings_page_bar");
  EXPECT_EQ(pbr::ViewCatalog::BarKey("storage_items"), "storage_items_bar");
  EXPECT_EQ(pbr::ViewCatalog::BarKey("settings_section"), "") << "a section's bar holds its title only";
  EXPECT_EQ(pbr::ViewCatalog::BarKey("blocked_people"), "");
  EXPECT_EQ(pbr::ViewCatalog::BarKey(""), "");
  EXPECT_EQ(pbr::ViewCatalog::ResolvePath("home_bar"), "views/home_bar.rml");
}
