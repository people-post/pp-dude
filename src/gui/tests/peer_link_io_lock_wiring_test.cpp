// The UI's peer-link reads must never wait for the mesh's io lock (#816): the pump holds it for a whole turn and may post
// to the UI from it, and the chat header reads the link every 400 ms (and the call screen does, once inside SDL's
// lifecycle watch on Android). They go through the lane instead: GetThreadPeerLink reads the node's guest, which answers
// as the lane last published (pp-cpp-amp's PublishLinkState, the mesh host's since v12); opening a chat warms the link
// with a task on the lane (the node's prefetch, pp-cpp-comms v0.4). Read from source, as the other wiring tests do: a
// direct read brought back into these paths fails here. Routing reads (the send path) stay as they are.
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

const std::string kConversations = std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/messaging/hub/";
/** Delivery's feature level: PeerAccess holds the peer links (CR029 move 2b). */
const std::string kDelivery = std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/delivery/hub/";

/** The member function's body: from `signature` to the closing brace at the signature line's own indent. */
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

/** The node's ports (pp-cpp-comms v0.4, MeshPeerPorts): the guest's reads, a prefetch posted to the lane. */
const std::string kPeerPort = std::string(PP_CPP_COMMS_SOURCE_DIR) + "/modules/delivery/PeerPort.cpp";

TEST(PeerLinkIoLockWiringTest, TheChatHeaderReadsWhatTheLanePublished) {
  const std::string body = Body(ReadFile(kConversations + "MeshDeliveryOrchestrator.cpp"),
                                "ThreadPeerLinkView MeshDeliveryOrchestrator::GetThreadPeerLink(");
  ASSERT_FALSE(body.empty()) << "GetThreadPeerLink not found";
  EXPECT_NE(body.find("peers_.LinkSnapshot(peer)"), std::string::npos) << "the peer's link, as delivery reads it";
  EXPECT_EQ(body.find("GetLinkSnapshot("), std::string::npos) << "no read of its own";
  // Delivery reads the node's guest: Amp's link-state reads, which answer as the lane last published while the host
  // publishes link state (ProductMesh turns it on; send_path_io_lock_wiring_test).
  const std::string reads =
      Body(ReadFile(kDelivery + "PeerAccess.cpp"), "mesh::MeshPeerLinkSnapshot PeerAccess::LinkSnapshot(");
  ASSERT_FALSE(reads.empty()) << "PeerAccess::LinkSnapshot not found";
  EXPECT_NE(reads.find("node_->Guest()"), std::string::npos) << "the guest's reads";
  for (const char* locked : {"WithIoLock", "RunOnLane", "->Amp()"}) {
    EXPECT_EQ(reads.find(locked), std::string::npos) << "no wait for the lane: " << locked;
  }
}

TEST(PeerLinkIoLockWiringTest, OpeningAChatWarmsTheLinkOnTheLane) {
  const std::string body =
      Body(ReadFile(kDelivery + "PeerAccess.cpp"), "void PeerAccess::WarmByKey(const std::string& peer_key)");
  ASSERT_FALSE(body.empty()) << "WarmByKey not found";
  EXPECT_NE(body.find("node_->Prefetch(peer_id)"), std::string::npos) << "the warm-up is the node's prefetch";
  EXPECT_EQ(body.find("GetLinkSnapshot("), std::string::npos) << "no read under the io lock from the caller";
  EXPECT_EQ(body.find("EnsureAssociation("), std::string::npos);
  // The product's prefetch (MeshPeerPorts) is a task on the lane: the dial happens inside it.
  const std::string prefetch = MemberBody(ReadFile(kPeerPort), "void Prefetch(const std::string& peer_id) override {");
  ASSERT_FALSE(prefetch.empty()) << "MeshPeerPorts' Prefetch not found";
  const size_t post = prefetch.find("lane->Post(");
  ASSERT_NE(post, std::string::npos) << "posted to the lane";
  EXPECT_GT(prefetch.find("EnsureAssociation("), post) << "the dial runs in the posted task";
}

TEST(PeerLinkIoLockWiringTest, ALaneTaskAfterADetachTouchesNothing) {
  // A prefetch queued before a rewire (which replaces the dial registry) or a stop: it checks the connectivity's objects
  // are still the ones it was posted for before it touches them.
  const std::string prefetch = MemberBody(ReadFile(kPeerPort), "void Prefetch(const std::string& peer_id) override {");
  ASSERT_FALSE(prefetch.empty()) << "MeshPeerPorts' Prefetch not found";
  const size_t alive = prefetch.find("pp::Lifetime::Alive(token, snapshot)");
  ASSERT_NE(alive, std::string::npos) << "a queued task checks the wiring it was posted for";
  EXPECT_LT(alive, prefetch.find("connectivity->Dial()")) << "before it reads the dial registry";
}

} // namespace
} // namespace pbr
