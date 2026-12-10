// The Amp fetches whose callers do slow work with the result complete on the io lane (a frame, a timeout, an open that
// failed) and must hand the caller to a worker there (#816): the attachment fetch may then download from the relay's
// CDN and decrypt the whole file, the card fetch writes the card store and contacts.json, the history fetch parses a
// page of messages. The card and history transports have behaviour tests of this; the chat-blob transport is read
// from source, as the other wiring tests do. And each lane turn is bounded: the mesh's role presets set Amp's turn
// budget (pp-cpp-mesh v11.3; one MeshLimits preset per role since v12), the mesh owner logs a slow turn.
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

TEST(LaneFetchCompletionWiringTest, TheChatBlobFetchHandsItsCallerToTheWorker) {
  const std::string body =
      Body(ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/messaging/attachments/AmpChatBlobTransport.cpp"),
           "void AmpChatBlobTransport::FetchChatBlobAsync(");
  ASSERT_FALSE(body.empty()) << "FetchChatBlobAsync not found";
  // Every lane-side completion goes through `finish`, which posts the caller's continuation to the worker.
  const size_t finish = body.find("auto finish = std::make_shared<std::function<void(Roe<std::vector<uint8_t>>)>>(");
  ASSERT_NE(finish, std::string::npos) << "one finish for every completion";
  const size_t takes = body.find("post_worker = post_worker_](Roe<std::vector<uint8_t>> value) {", finish);
  ASSERT_NE(takes, std::string::npos) << "the lane-side finish takes the worker";
  const size_t hop = body.find("RunWorker(post_worker,", takes);
  ASSERT_NE(hop, std::string::npos) << "and hands the caller to it";
  const size_t caller = body.find("on_done(std::move(*value));", takes);
  ASSERT_NE(caller, std::string::npos);
  EXPECT_LT(hop, caller) << "the caller runs inside the worker task";
  // The open's answer, its frame and its deadline (pp-cpp-comms v0.4: on the node's port) all end in `finish`.
  const size_t ask = body.find("OpenAndAsk(", caller);
  ASSERT_NE(ask, std::string::npos) << "the fetch opens and asks on the port";
  EXPECT_NE(body.find("(*finish)(", ask), std::string::npos) << "its completions go through finish";
}

TEST(LaneFetchCompletionWiringTest, EachLaneTurnIsBoundedAndASlowOneLogged) {
  // A burst of lane work yields to the socket and keepalives after 10 ms: every role's preset, which the host applies
  // to Amp at its start (pp-cpp-mesh v11.3) — the owner set it itself until then.
  const std::string presets = ReadFile(std::string(PP_CPP_MESH_SOURCE_DIR) + "/src/host/AmpLinkConfig.cpp");
  ASSERT_FALSE(presets.empty()) << "the mesh's role presets not found";
  // One MeshLimits preset per role (pp-cpp-mesh v12): the turn budget is set after the role's own values, for every role.
  const std::string preset = Body(presets, "MeshLimits PresetFor(");
  ASSERT_FALSE(preset.empty()) << "PresetFor not found";
  const std::string bound = "limits.turn_budget = milliseconds(10);";
  const size_t ten_ms = preset.find(bound);
  ASSERT_NE(ten_ms, std::string::npos) << "a turn is bounded at 10 ms";
  EXPECT_EQ(preset.find("turn_budget", ten_ms + bound.size()), std::string::npos)
      << "once, for phone, desktop and serving node";
  EXPECT_LT(preset.find("case MeshRole::ServingNode:"), ten_ms) << "after the role's switch: every role's";
  const std::string host = ReadFile(std::string(PP_CPP_MESH_SOURCE_DIR) + "/src/host/MeshHost.cpp");
  EXPECT_NE(host.find("amp_->Runtime().SetTurnBudget(limits_.turn_budget"), std::string::npos)
      << "the host applies the role's budget (an operator's mesh.limits may override it)";

  // The owner (ProductMesh, capability-repos CR018) neither overrides it nor drives Amp's reporter itself: it observes.
  const std::string owner = ReadFile(std::string(PP_SOURCE_DIR) + "/src/feature/product/ProductMesh.cpp");
  EXPECT_EQ(owner.find("SetTurnBudget("), std::string::npos) << "the role's preset, not the owner's";
  EXPECT_EQ(owner.find("turn_budget"), std::string::npos) << "no tuning of it either";
  const std::string body = Body(owner, "void ProductMesh::WatchLaneTurns()");
  ASSERT_FALSE(body.empty()) << "WatchLaneTurns not found";
  EXPECT_NE(body.find("mesh_->AddSlowTurnObserver(kSlowMeshTurn,"), std::string::npos) << "the host's observer";
  EXPECT_EQ(body.find("SetSlowTurnReporter("), std::string::npos) << "Amp's one reporter is the host's";
}

} // namespace
} // namespace pbr
