// The Amp fetches whose callers do slow work with the result complete on the io lane (a frame, a timeout, an open that
// failed) and must hand the caller to a worker there (#816): the attachment fetch may then download from the relay's
// CDN and decrypt the whole file, the card fetch writes the card store and contacts.json, the history fetch parses a
// page of messages. The card and history transports have behaviour tests of this; pp-cpp-comms checks the chat-blob
// transport's source (transport_source_rules_test). And each lane turn is bounded: the mesh's role presets set Amp's turn
// budget (pp-cpp-mesh checks it in MeshHostMethodsTest), and the mesh owner leaves it alone and logs a slow turn.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

namespace pbr {
namespace {

/** A source file's text with LF line ends: Windows CI checks sources out with CRLF (core.autocrlf). */
std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  std::erase(text, '\r');
  return text;
}

/** The body of the function whose definition starts with `signature` (up to its closing brace at column 0). */
std::string Body(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) {
    return {};
  }
  const size_t end = source.find("\n}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

TEST(LaneFetchCompletionWiringTest, TheMeshOwnerKeepsTheRolesTurnBudgetAndLogsASlowTurn) {
  // The owner (ProductMesh, capability-repos CR018) neither overrides the role's turn budget nor drives Amp's reporter
  // itself: it observes.
  const std::string owner = ReadFile(std::string(PP_SOURCE_DIR) + "/src/product/ProductMesh.cpp");
  EXPECT_EQ(owner.find("SetTurnBudget("), std::string::npos) << "the role's preset, not the owner's";
  EXPECT_EQ(owner.find("turn_budget"), std::string::npos) << "no tuning of it either";
  const std::string body = Body(owner, "void ProductMesh::WatchLaneTurns()");
  ASSERT_FALSE(body.empty()) << "WatchLaneTurns not found";
  EXPECT_NE(body.find("mesh_->AddSlowTurnObserver(kSlowMeshTurn,"), std::string::npos) << "the host's observer";
  EXPECT_EQ(body.find("SetSlowTurnReporter("), std::string::npos) << "Amp's one reporter is the host's";
}

} // namespace
} // namespace pbr
