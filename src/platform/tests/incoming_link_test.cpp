#include "platform/IncomingLink.h"

#include "common/runtime/AppRuntime.h"
#include "platform/types/Names.h"
#include "common/runtime/AppRuntime.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>

#include <random>
#include <string>
#include <vector>

namespace pp::dude::platform {
namespace {

TEST(IncomingLinkTest, ASchemeIsALinkAPathIsNot) {
  EXPECT_TRUE(IncomingLink::LooksLikeLink("pp-browser-contact-v1:eyJh"));
  EXPECT_TRUE(IncomingLink::LooksLikeLink("https://example.com"));
  EXPECT_FALSE(IncomingLink::LooksLikeLink("/Users/me/photo.png"));
  EXPECT_FALSE(IncomingLink::LooksLikeLink("C:\\photo.png")) << "a drive letter";
  EXPECT_FALSE(IncomingLink::LooksLikeLink("no scheme"));
  EXPECT_FALSE(IncomingLink::LooksLikeLink("1x:y"));
}

TEST(IncomingLinkTest, LinksBeforeTheHandlerWaitForIt) {
  AppRuntime::Initialize(AppRuntimeConfig{});
  std::vector<std::string> taken;
  IncomingLink::Deliver("pp-browser-contact-v1:first");
  AppRuntime::RunUITasks();
  IncomingLink::SetHandler([&](std::string link) { taken.push_back(std::move(link)); });
  IncomingLink::Deliver("pp-browser-contact-v1:second");
  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  EXPECT_EQ(taken, (std::vector<std::string>{"pp-browser-contact-v1:first", "pp-browser-contact-v1:second"}));
  IncomingLink::SetHandler({});
  AppRuntime::Shutdown();
}

TEST(IncomingLinkTest, ACardFileIsDeliveredOnlyWhenItCouldBeOne) {
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("pp-incoming-card-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
       std::to_string(std::random_device{}()));
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "alice.ppcard") << R"({"format":"pp-card"})";
  std::ofstream(dir / "big.ppcard") << std::string(128 * 1024 + 1, 'x');
  std::ofstream(dir / "photo.png") << "png";

  AppRuntime::Initialize(AppRuntimeConfig{});
  std::vector<std::string> taken;
  IncomingLink::SetHandler([&](std::string link) { taken.push_back(std::move(link)); });
  EXPECT_TRUE(IncomingLink::DeliverIfCardFile((dir / "alice.ppcard").string()));
  EXPECT_FALSE(IncomingLink::DeliverIfCardFile((dir / "big.ppcard").string())) << "over 128 KiB: never read";
  EXPECT_FALSE(IncomingLink::DeliverIfCardFile((dir / "photo.png").string())) << "not a card's extension";
  EXPECT_FALSE(IncomingLink::DeliverIfCardFile((dir / "missing.ppcard").string()));
  ASSERT_TRUE(AppRuntime::DrainWorkersThenUI());
  EXPECT_EQ(taken, (std::vector<std::string>{R"({"format":"pp-card"})"}));
  IncomingLink::SetHandler({});
  AppRuntime::Shutdown();
  std::filesystem::remove_all(dir);
}

} // namespace
} // namespace pp::dude::platform
