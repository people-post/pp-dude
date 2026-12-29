// The app's start and quit, read from source as the other wiring tests do: Application needs a window, so no test here
// makes one.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace pbr {
namespace {

std::string ReadSource(const std::string& path) {
  std::ifstream in(std::filesystem::path(PP_SOURCE_DIR) / path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// ~NodesController takes its watch off the engine's relays, which are the product's: it goes while they are there. It
// used to go with the other members, after product_.reset(), and the app crashed at every quit.
TEST(AppQuitWiringTest, TheNodeScreensGoBeforeTheEngineTheyWatch) {
  const std::string app = ReadSource("src/app/Application.cpp");
  const size_t start = app.find("Application::~Application() {");
  ASSERT_NE(start, std::string::npos);
  const std::string body = app.substr(start, app.find("\n}", start) - start);
  const size_t shutdown = body.find("Shutdown();");
  const size_t nodes = body.find("nodes_.reset();");
  const size_t facade = body.find("messaging_facade_.reset();");
  const size_t product = body.find("product_.reset();");
  ASSERT_NE(shutdown, std::string::npos);
  ASSERT_NE(nodes, std::string::npos);
  ASSERT_NE(facade, std::string::npos);
  ASSERT_NE(product, std::string::npos);
  EXPECT_LT(shutdown, nodes) << "its workers have stopped";
  EXPECT_LT(nodes, facade);
  EXPECT_LT(nodes, product);
}

TEST(AppQuitWiringTest, AClosedPeerDoesNotEndTheApp) {
  const std::string main = ReadSource("src/app/main.cpp");
  const size_t ignored = main.find("IgnoreBrokenPipeSignal();");
  ASSERT_NE(ignored, std::string::npos);
  EXPECT_LT(ignored, main.find("pbr::Application app;"));
}

} // namespace
} // namespace pbr
