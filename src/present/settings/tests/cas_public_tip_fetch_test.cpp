#include "present/settings/CasLibraryCommands.h"

#include "content/CasLibrary.h"
#include "content/testing/InMemoryObjectIndex.h"
#include "delivery/RelayClients.h"
#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pp::dude::present {
namespace {

/** A peer's blob transport that keeps the fetch's answer until the test gives it. */
class HeldAnswerBlob : public IChatBlobPeerClient {
public:
  bool IsPeerReachable(const std::string&) const override { return true; }
  Roe<std::vector<uint8_t>> FetchChatBlob(const ChatBlobRequest&) override { return Error("not used"); }
  Roe<void> PushChatBlob(const ChatBlobRequest&, const std::vector<uint8_t>&) override { return Error("not used"); }
  void FetchChatBlobAsync(const ChatBlobRequest&, std::function<void(Roe<std::vector<uint8_t>>)> on_done) override {
    answer = std::move(on_done);
  }

  std::function<void(Roe<std::vector<uint8_t>>)> answer;
};

class CasPublicTipFetchTest : public ::testing::Test {
protected:
  CasPublicTipFetchTest()
      : dir_(std::filesystem::temp_directory_path() /
             ("pp_cas_tip_fetch_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()))) {
    std::filesystem::create_directories(dir_);
    content_ = content::MakeInMemoryIndexedCasStore(dir_.string(), "profile");
  }
  ~CasPublicTipFetchTest() override {
    content_.reset();
    std::error_code ec;
    std::filesystem::remove_all(dir_, ec);
  }

  const std::string tip_ = content::FormatCasPublicTip(std::string(64, 'a'));
  std::filesystem::path dir_;
  std::shared_ptr<CasStore> content_;
};

// A mesh detach or re-attach drops the hub's hold on the transport while a fetch waits for its answer: the fetch keeps
// the transport until the answer has run, then lets go of it.
TEST_F(CasPublicTipFetchTest, TheFetchHoldsTheTransportUntilItsAnswerHasRun) {
  auto blob = std::make_shared<HeldAnswerBlob>();
  const std::weak_ptr<HeldAnswerBlob> held = blob;
  std::optional<Roe<void>> done;
  FetchCasPublicTipForSettingsAsync(content_, blob, "me-account", tip_, "peer-account",
                                    [&done](Roe<void> result) { done = std::move(result); });
  blob.reset(); // the hub let go (a detach)
  ASSERT_FALSE(held.expired()) << "the waiting fetch keeps the transport";
  auto answer = std::move(held.lock()->answer);
  ASSERT_TRUE(answer);
  answer(Error("the peer went away"));
  ASSERT_TRUE(done);
  EXPECT_FALSE(*done);
  answer = nullptr;
  EXPECT_TRUE(held.expired()) << "once answered, nothing keeps it";
}

TEST_F(CasPublicTipFetchTest, NoTransportIsRefusedAtOnce) {
  std::optional<Roe<void>> done;
  FetchCasPublicTipForSettingsAsync(content_, nullptr, "me-account", tip_, "peer-account",
                                    [&done](Roe<void> result) { done = std::move(result); });
  ASSERT_TRUE(done);
  EXPECT_FALSE(*done);
}

} // namespace
} // namespace pp::dude::present
