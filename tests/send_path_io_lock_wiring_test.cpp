// The send path never waits for the io lane's turn (#816, step 4): each transport's reachability check reads the guest
// (Amp's AmpGuest, through the node's ports since CR031 step 9), which answers as the lane last published while the
// app's mesh publishes link state. The app's own side is read from source here, as the other wiring tests do: a direct
// read under the io lock brought back into these paths fails here. pp-cpp-comms tests its side: a call's legs answer
// while the lane is held (LivePairLegsTest.FramesCountersAndAStartNeverWaitForTheLane), and the hub and the chats'
// files take no lane turn (TransportSourceRulesTest.TheHubAndTheChatsFilesTakeNoLaneTurn).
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

/**
 * No read of the links that takes the io lock: only the guest's reads (Amp's AmpGuest, directly or through a port),
 * which answer as the lane last published while the host publishes link state (pp-cpp-amp v7.7.1; ProductMesh turns
 * it on, below) — and nothing that reaches past the guest for Amp's runtime or waits for the lane's turn.
 */
void ExpectOnlyGuestReads(const std::string& body, const std::string& reads, const std::string& where) {
  ASSERT_FALSE(body.empty()) << where << " not found";
  EXPECT_NE(body.find(reads), std::string::npos) << where << " reads through " << reads;
  for (const char* locked : {"WithIoLock", "RunOnLane", "->Amp()", "Links()", "Reachability()"}) {
    EXPECT_EQ(body.find(locked), std::string::npos) << where << " reaches " << locked;
  }
}

const std::string kBroadcastRpc = std::string(PP_SOURCE_DIR) + "/modules/broadcast/hub/BroadcastRpc.cpp";

TEST(SendPathIoLockWiringTest, EveryTransportsReachabilityReadsTheGuest) {
  // The comms transports and PeerTargets::Pick are checked in pp-cpp-comms (transport_source_rules_test), the mesh's
  // ports in pp-cpp-mesh (MeshPortTest).
  // Broadcast's (this tree, on the same ports): each request checks its port's reach first, a PeerId picked from the
  // port's guest.
  const std::string rpc = ReadFile(kBroadcastRpc);
  ExpectOnlyGuestReads(Body(rpc, "bool PortCanReach("), "Pick(port->Guest()", "PortCanReach");
  const std::string trip = Body(rpc, "void PortRoundTrip(");
  ASSERT_FALSE(trip.empty()) << "PortRoundTrip not found";
  EXPECT_LT(trip.find("PortCanReach(port, reach, peer_id)"), trip.find("AskPeer("))
      << "a peer it cannot reach is not opened";
  ExpectOnlyGuestReads(
      Body(ReadFile(std::string(PP_SOURCE_DIR) + "/modules/broadcast/hub/AmpPeerAnnounceTransport.cpp"),
           "bool AmpPeerAnnounceTransport::IsPeerReachable("),
      "PortCanReach(", "AmpPeerAnnounceTransport::IsPeerReachable");
}

TEST(SendPathIoLockWiringTest, TheAppsMeshPublishesItsLinkState) {
  // What makes the guest's reads lock-free off the lane: the host publishes link state (mesh v12's host method), from
  // the mesh's start on.
  const std::string mesh = ReadFile(std::string(PP_SOURCE_DIR) + "/src/product/ProductMesh.cpp");
  const std::string start = Body(mesh, "void ProductMesh::StartLinkState(");
  ASSERT_FALSE(start.empty()) << "ProductMesh::StartLinkState not found";
  EXPECT_NE(start.find("mesh_->PublishLinkState();"), std::string::npos);
  EXPECT_EQ(mesh.find("->Amp()"), std::string::npos) << "no reach past the host for Amp's runtime";
}

TEST(SendPathIoLockWiringTest, DebugBuildsLogWhatStillWaitsForTheLane) {
  // pp-cpp-amp's off-lane report (#816 step 5): a Debug app logs each place off the lane that still takes the io lock
  // outside a setup call; the reads kept under the lock on purpose say so with a setup scope.
  const std::string app = ReadFile(std::string(PP_SOURCE_DIR) + "/src/app/Application.cpp");
  const size_t installed = app.find("IoLaneMutex::SetOffLaneReporter(&ReportOffLaneLock)");
  ASSERT_NE(installed, std::string::npos);
  EXPECT_LT(app.rfind("#if !defined(NDEBUG)", installed), installed) << "Debug builds only";
  EXPECT_NE(app.find("IoLaneMutex::SetOffLaneReporter(nullptr)"), std::string::npos) << "cleared at teardown";
}

} // namespace
} // namespace pbr
