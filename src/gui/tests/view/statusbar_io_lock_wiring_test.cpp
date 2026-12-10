// The status bar is drawn inside SDL's event watch during a live window resize (BrowserHost's LiveResizeEventWatch). What
// it reads must never wait for the mesh's io lock: the pump holds that lock for a whole turn and may post to the UI from
// it, which needs SDL's watch lock — a deadlock (#816). Its ports are read from their source, as the other wiring tests
// do: a WithIoLock (or a link-table read, which needs the lock) brought back into them fails here. Since pp-cpp-comms
// v0.3.1 they read pp-cpp-mesh's operator snapshot, which is read here too.
#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <string>

namespace pbr {
namespace {

/** A source file's text with LF line ends: Windows CI checks sources out with CRLF (core.autocrlf), and the body
 * search below looks for "\n}\n". */
std::string ReadFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  std::string text = out.str();
  std::erase(text, '\r');
  return text;
}

TEST(StatusbarIoLockWiringTest, TheStatusbarPortsTakeNoIoLock) {
  const std::string source =
      ReadFile(std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/messaging/hub/MessagingShellPorts.cpp");
  ASSERT_FALSE(source.empty()) << "MessagingShellPorts.cpp not found";
  EXPECT_EQ(source.find("WithIoLock"), std::string::npos) << "the status bar must not wait for the io lock";
  EXPECT_EQ(source.find("RunAndWait"), std::string::npos) << "nor run a task on the lane and wait for it";
  EXPECT_EQ(source.find(".Links()"), std::string::npos) << "the link table is read under the io lock";
  EXPECT_NE(source.find("hub.MeshLinkCount()"), std::string::npos) << "the link count is the one the lane published";
  // pp-cpp-comms v0.3.1 reads the mesh through its host methods (CR031 step 8): the operator snapshot, not the
  // services' pointers.
  EXPECT_NE(source.find("->OperatorSnapshot()"), std::string::npos) << "the relays, parked relays and reachability";
  for (const char* pointer : {"->Reachability()", "->Amp()", "->AmpCircuitServer()", "->AmpMediaRelayServer()",
                              "->AmpCircuitClient()", "->AmpDht()"}) {
    EXPECT_EQ(source.find(pointer), std::string::npos) << "read through the snapshot, not " << pointer;
  }
}

TEST(StatusbarIoLockWiringTest, TheOperatorSnapshotTakesNoIoLock) {
  // What the status bar now reads (MeshHost::OperatorSnapshot) must not wait for the lane either: the link count is
  // Amp's lock-free CountLinks (pp-cpp-amp v7.7.1), the lane's own counts are posted for next time, not waited for.
  const std::string source = ReadFile(std::string(PP_CPP_MESH_SOURCE_DIR) + "/src/host/MeshHost.cpp");
  const size_t start = source.find("MeshOperatorSnapshot MeshHost::OperatorSnapshot() {");
  ASSERT_NE(start, std::string::npos) << "MeshHost::OperatorSnapshot not found";
  const std::string body = source.substr(start, source.find("\n}\n", start) - start);
  EXPECT_NE(body.find("runtime.CountLinks()"), std::string::npos) << "the count Amp keeps without the lock";
  EXPECT_NE(body.find("runtime.PostToIo("), std::string::npos) << "the lane's counts are asked for, not waited for";
  for (const char* waits : {"WithIoLock", "RunOnLane", "RunAndWait", ".Links()", "GetLinkSnapshot("}) {
    EXPECT_EQ(body.find(waits), std::string::npos) << "the snapshot waits for the lane: " << waits;
  }
}

TEST(StatusbarIoLockWiringTest, TheLinkCountIsPublishedFromTheLane) {
  // The count is the mesh owner's (ProductMesh, capability-repos CR018); the hub forwards it.
  const std::string source = ReadFile(std::string(PP_SOURCE_DIR) + "/src/feature/product/ProductMesh.cpp");
  ASSERT_FALSE(source.empty()) << "ProductMesh.cpp not found";
  const size_t start = source.find("void ProductMesh::StartLinkState()");
  ASSERT_NE(start, std::string::npos);
  const std::string body = source.substr(start, source.find("\n}\n", start) - start);
  // Counted on the lane at each link event (the host's listener), from Amp's count that takes no io lock (v7.7.1).
  EXPECT_NE(body.find("mesh_->AddLinkEventListener("), std::string::npos) << "counted on the lane, at each change";
  EXPECT_NE(body.find("guest.CountLinks()"), std::string::npos) << "Amp's lock-free count";
  EXPECT_NE(body.find("mesh_->PublishLinkState();"), std::string::npos)
      << "the mesh's owner turns publishing on, through the host's method (mesh v12)";
  EXPECT_EQ(body.find("->Amp()"), std::string::npos) << "not through Amp's runtime";
  EXPECT_EQ(body.find("WithIoLock"), std::string::npos);
  EXPECT_EQ(body.find("RunOnLane"), std::string::npos);
  EXPECT_EQ(body.find("OperatorSnapshot()"), std::string::npos) << "not from the lane's own callbacks";
  // The session stops the mesh (SessionMesh, step 2a-4): the listener goes first.
  const std::string session = ReadFile(std::string(PP_SOURCE_DIR) + "/src/feature/product/SessionMesh.cpp");
  const size_t stop = session.find("void SessionMesh::StopMesh()");
  ASSERT_NE(stop, std::string::npos);
  const std::string stop_body = session.substr(stop, session.find("\n}\n", stop) - stop);
  EXPECT_NE(stop_body.find("mesh_.StopLinkState();"), std::string::npos) << "the listener goes";
  EXPECT_LT(stop_body.find("mesh_.StopLinkState();"), stop_body.find("mesh_.Release();")) << "before the runtime does";
}

} // namespace
} // namespace pbr
