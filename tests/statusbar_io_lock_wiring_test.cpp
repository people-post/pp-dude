// The status bar is drawn inside SDL's event watch during a live window resize (BrowserHost's LiveResizeEventWatch). What
// it reads must never wait for the mesh's io lock: the pump holds that lock for a whole turn and may post to the UI from
// it, which needs SDL's watch lock — a deadlock (#816). The status bar's ports are pp-cpp-comms', which checks that
// they take no lane turn (since v0.52.0); here, the link count they show is the one the app's mesh publishes from the
// lane.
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

TEST(StatusbarIoLockWiringTest, TheLinkCountIsPublishedFromTheLane) {
  // The count is the mesh owner's (ProductMesh, capability-repos CR018); the hub forwards it.
  const std::string source = ReadFile(std::string(PP_SOURCE_DIR) + "/src/product/ProductMesh.cpp");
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
  const std::string session = ReadFile(std::string(PP_SOURCE_DIR) + "/src/product/SessionMesh.cpp");
  const size_t stop = session.find("void SessionMesh::StopMesh()");
  ASSERT_NE(stop, std::string::npos);
  const std::string stop_body = session.substr(stop, session.find("\n}\n", stop) - stop);
  EXPECT_NE(stop_body.find("mesh_.StopLinkState();"), std::string::npos) << "the listener goes";
  EXPECT_LT(stop_body.find("mesh_.StopLinkState();"), stop_body.find("mesh_.Release();")) << "before the runtime does";
}

} // namespace
} // namespace pbr
