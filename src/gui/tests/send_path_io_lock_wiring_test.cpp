// The send path never waits for the io lane's turn (#816, step 4): each transport's reachability check reads the guest
// (Amp's AmpGuest, through the node's ports since CR031 step 9), which answers as the lane last published while the
// app's mesh publishes link state; a call's media frames are posted to the lane (LaneFramePoster), and the hub's
// warm-mark clear is posted. Read from source, as the other wiring tests do: a direct read under the io lock
// brought back into these paths fails here. A call's legs are pp-cpp-comms' LivePairLegs on pp-cpp-mesh's live paths
// (LivePaths, CR031 step 8): what the call did on Amp's links itself, the paths do now, so both are read.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>
#include <utility>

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
 * The body of the member function whose definition starts with `signature` inside a class (up to the closing brace at
 * the signature line's own indent).
 */
std::string MemberBody(const std::string& source, const std::string& signature) {
  const size_t start = source.find(signature);
  if (start == std::string::npos) {
    return {};
  }
  const size_t line = source.rfind('\n', start);
  const std::string indent = source.substr(line + 1, start - line - 1);
  const size_t end = source.find("\n" + indent + "}\n", start);
  return source.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

const std::string kCallLegs = std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/live/transport/LivePairLegs.cpp";
const std::string kLivePaths = std::string(PP_CPP_MESH_SOURCE_DIR) + "/src/live/LivePaths.cpp";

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

const std::string kBroadcastPort =
    std::string(PP_SOURCE_DIR) + "/capabilities/broadcast/src/feature/broadcast/BroadcastPortRpc.cpp";

TEST(SendPathIoLockWiringTest, EveryTransportsReachabilityReadsTheGuest) {
  // The comms transports (pp-cpp-comms v0.4, on the node's ports): a key's PeerId picked from the guest's reads.
  for (const auto& [file, function] : {
           std::pair<const char*, const char*>{"modules/messaging/attachments/AmpChatBlobTransport.cpp",
                                               "bool AmpChatBlobTransport::IsPeerReachable("},
           {"modules/messaging/hub/AmpChatHistoryTransport.cpp", "bool AmpChatHistoryTransport::IsPeerReachable("},
           {"modules/delivery/AmpDirectChatTransport.cpp", "std::string AmpDirectChatTransport::ReachableKey("},
       }) {
    ExpectOnlyGuestReads(Body(ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/" + file), function),
                         "Pick(port_->Guest()", function);
  }
  ExpectOnlyGuestReads(
      Body(ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/delivery/AmpDirectChatTransport.cpp"),
           "bool AmpDirectChatTransport::IsPeerConnected("),
      "port_->Guest()", "AmpDirectChatTransport::IsPeerConnected");
  ExpectOnlyGuestReads(Body(ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/delivery/PeerPort.cpp"),
                            "std::string PeerTargets::Pick("),
                       "guest->GetLinkSnapshot(", "PeerTargets::Pick");

  // Broadcast's (this tree): each request checks its port's reach first, and a mesh port's reads are its guest's.
  const std::string port = ReadFile(kBroadcastPort);
  ExpectOnlyGuestReads(MemberBody(port, "bool CanReach(const std::string& peer_id) const override {\n    return"),
                       "port_->IsReachable(", "MeshPortAdapter::CanReach");
  const std::string trip = Body(port, "void PortRoundTrip(");
  ASSERT_FALSE(trip.empty()) << "PortRoundTrip not found";
  EXPECT_LT(trip.find("port->CanReach(peer_id)"), trip.find("port->Open(")) << "a peer it cannot reach is not opened";
  ExpectOnlyGuestReads(Body(ReadFile(std::string(PP_SOURCE_DIR) +
                                     "/capabilities/broadcast/src/feature/broadcast/AmpPeerAnnounceTransport.cpp"),
                            "bool AmpPeerAnnounceTransport::IsPeerReachable("),
                       "port->CanReach(", "AmpPeerAnnounceTransport::IsPeerReachable");
  const std::string mesh_port = ReadFile(std::string(PP_CPP_MESH_SOURCE_DIR) + "/src/connectivity/MeshPort.cpp");
  for (const char* read : {"bool MeshPort::IsConnected(", "bool MeshPort::IsReachable("}) {
    ExpectOnlyGuestReads(Body(mesh_port, read), "Guest()", read);
  }
}

TEST(SendPathIoLockWiringTest, TheAppsMeshPublishesItsLinkState) {
  // What makes the guest's reads lock-free off the lane: the host publishes link state (mesh v12's host method), from
  // the mesh's start on.
  const std::string mesh = ReadFile(std::string(PP_SOURCE_DIR) + "/src/feature/product/ProductMesh.cpp");
  const std::string start = Body(mesh, "void ProductMesh::StartLinkState(");
  ASSERT_FALSE(start.empty()) << "ProductMesh::StartLinkState not found";
  EXPECT_NE(start.find("mesh_->PublishLinkState();"), std::string::npos);
  EXPECT_EQ(mesh.find("->Amp()"), std::string::npos) << "no reach past the host for Amp's runtime";
}

TEST(SendPathIoLockWiringTest, ACallsMediaFramesArePostedToTheLane) {
  // The call seals the frame and hands it to its path set from the sender's thread ...
  const std::string legs = Body(ReadFile(kCallLegs), "Roe<void> LivePairLegs::SendMedia(");
  ASSERT_FALSE(legs.empty()) << "LivePairLegs::SendMedia not found";
  EXPECT_NE(legs.find("set->Send("), std::string::npos) << "onto the active path";
  EXPECT_EQ(legs.find("WithIoLock"), std::string::npos) << "a frame never waits for the lane's turn";
  EXPECT_EQ(legs.find("RunOnLane"), std::string::npos) << "nor runs on the lane and waits";
  // ... and the paths post its write to the lane, at most so many waiting.
  const std::string paths = MemberBody(ReadFile(kLivePaths), "LivePathRoe Send(const uint64_t id,");
  ASSERT_FALSE(paths.empty()) << "LivePaths' Send not found";
  EXPECT_NE(paths.find("frame_poster.Post(runtime,"), std::string::npos) << "posted, at most so many waiting";
  EXPECT_EQ(paths.find("WithIoLock"), std::string::npos) << "a frame never waits for the lane's turn";
}

TEST(SendPathIoLockWiringTest, TheHubTakesNoIoLock) {
  const std::string source =
      ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/messaging/hub/ConversationsHub.cpp");
  ASSERT_FALSE(source.empty());
  EXPECT_EQ(source.find("WithIoLock"), std::string::npos) << "the warm-mark clear is posted";
}

TEST(SendPathIoLockWiringTest, NobodyDrivesTheLaneByHand) {
  // Pump() from a thread that is not the lane's driver takes the io lock, waits for the turn, then is refused.
  for (const std::string& file : {kCallLegs, kLivePaths}) {
    const std::string calls = ReadFile(file);
    ASSERT_FALSE(calls.empty()) << file;
    EXPECT_EQ(calls.find(".Pump()"), std::string::npos) << file << ": a post wakes the pump";
  }
  const std::string hub =
      ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/messaging/hub/ConversationsHub.cpp");
  EXPECT_EQ(hub.find("AmpDht()->Tick()"), std::string::npos) << "the DHT ticks on the lane (MeshHost's io tick)";
}

TEST(SendPathIoLockWiringTest, ACallsCountersReadThePublishedStats) {
  // Read after every task of the calls owner (CallStack's after-task hook): never under the io lock. The call asks its
  // path set, which reads the stats the lane published for the active path's link.
  const std::string legs = Body(ReadFile(kCallLegs), "LiveLinkCounters LivePairLegs::ActiveLinkCounters() const {");
  ASSERT_FALSE(legs.empty()) << "LivePairLegs::ActiveLinkCounters not found";
  EXPECT_NE(legs.find("set->Counters()"), std::string::npos);
  EXPECT_EQ(legs.find("WithIoLock"), std::string::npos);
  const std::string paths = MemberBody(ReadFile(kLivePaths), "LivePathCounters Counters(const uint64_t id) const {");
  ASSERT_FALSE(paths.empty()) << "LivePaths' Counters not found";
  EXPECT_NE(paths.find("runtime.PublishedConnectionStats("), std::string::npos);
  EXPECT_EQ(paths.find("LinkConnectionStats("), std::string::npos) << "the live read takes the io lock";
  EXPECT_EQ(paths.find("WithIoLock"), std::string::npos);
}

TEST(SendPathIoLockWiringTest, AContactsRegistrationReadsThePublishedAddress) {
  // RegisterContactEndpoints runs from the UI thread (after a reachability update) and per contact.
  const std::string body = Body(ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/delivery/hub/PeerAccess.cpp"),
                                "void PeerAccess::RegisterContactEndpoints(");
  ASSERT_FALSE(body.empty()) << "RegisterContactEndpoints not found";
  // pp-cpp-comms v0.4: it reads no link state at all (it registers the contact's addresses under the PeerIds they
  // name), so nothing in it waits for the lane's turn.
  for (const char* read : {"PreferredMultiaddr(", "GetLinkSnapshot(", "IsConnected(", "WithIoLock", "RunOnLane"}) {
    EXPECT_EQ(body.find(read), std::string::npos) << "reads " << read;
  }
  EXPECT_NE(body.find("RegisterEndpoints("), std::string::npos);
}

TEST(SendPathIoLockWiringTest, DebugBuildsLogWhatStillWaitsForTheLane) {
  // pp-cpp-amp's off-lane report (#816 step 5): a Debug app logs each place off the lane that still takes the io lock
  // outside a setup call; the reads kept under the lock on purpose say so with a setup scope.
  const std::string app = ReadFile(std::string(PP_SOURCE_DIR) + "/src/app/Application.cpp");
  const size_t installed = app.find("IoLaneMutex::SetOffLaneReporter(&ReportOffLaneLock)");
  ASSERT_NE(installed, std::string::npos);
  EXPECT_LT(app.rfind("#if !defined(NDEBUG)", installed), installed) << "Debug builds only";
  EXPECT_NE(app.find("IoLaneMutex::SetOffLaneReporter(nullptr)"), std::string::npos) << "cleared at teardown";
  // A call's leg used to start under the io lock in a setup scope; on the live paths it takes no lock at all: the
  // start is posted to the lane, so nothing is left for the report to name.
  const std::string leg = Body(ReadFile(kCallLegs), "LiveLinkId LivePairLegs::StartLink(");
  ASSERT_FALSE(leg.empty()) << "LivePairLegs::StartLink not found";
  EXPECT_NE(leg.find("lane.PostToIo("), std::string::npos) << "the leg starts on the lane";
  EXPECT_EQ(leg.find("WithIoLock"), std::string::npos) << "and never waits for its turn";
  EXPECT_EQ(ReadFile(kCallLegs).find("WithIoLock"), std::string::npos) << "nothing of the call's legs does";
}

} // namespace
} // namespace pbr
