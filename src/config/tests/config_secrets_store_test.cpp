#include "config/ConfigSecretsStore.h"

#include "core/crypto/CryptoConstants.h"
#include "core/crypto/ProfileSecretsEngine.h"
#include "common/Logger.h"

#include <filesystem>
#include <algorithm>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "config/types/Names.h"

namespace pp::dude::config {
namespace {

ByteVector Dek(const uint8_t fill) {
  return ByteVector(kDataEncryptionKeySize, fill);
}

/** The store's log lines (a logger's handlers cannot be taken off: one for the process, emptied per test). */
class StoreLogCapture : public logging::Handler {
public:
  static StoreLogCapture& Start() {
    static const std::shared_ptr<StoreLogCapture> capture = [] {
      auto made = std::make_shared<StoreLogCapture>();
      logging::getLogger("ConfigSecretsStore").addHandler(made);
      return made;
    }();
    capture->Clear();
    return *capture;
  }
  void emit(logging::Level, const std::string&, const std::string& message) override {
    std::lock_guard<std::mutex> lock(mutex_);
    lines_.push_back(message);
  }
  void Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    lines_.clear();
  }
  bool Has(const std::string& needle) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::any_of(lines_.begin(), lines_.end(),
                       [&](const std::string& line) { return line.find(needle) != std::string::npos; });
  }

private:
  mutable std::mutex mutex_;
  std::vector<std::string> lines_;
};

/** Holds what the store posts until the test runs it (the app's UI queue). */
struct HeldPosts {
  std::vector<std::function<void()>> tasks;
  ConfigSecretsStore::PostTask Poster() {
    return [this](std::function<void()> task) { tasks.push_back(std::move(task)); };
  }
  void RunAll() {
    auto now = std::move(tasks);
    tasks.clear();
    for (auto& task : now) {
      task();
    }
  }
};

// PB-034: the codec round-trips, binds to the profile id and the DEK, and rejects other schemas.
TEST(ConfigSecretsStoreTest, SealAndOpenRoundTripBoundToDekAndProfile) {
  const ConfigSecrets secrets{.llm_api_key = "sk-typed"};
  auto blob = ConfigSecretsStore::Seal(Dek(1), "profile-a", secrets);
  ASSERT_TRUE(static_cast<bool>(blob)) << blob.error().message;
  const std::string raw(blob->begin(), blob->end());
  EXPECT_EQ(raw.find("sk-typed"), std::string::npos) << "the key must not be readable in the file";

  auto opened = ConfigSecretsStore::Open(Dek(1), "profile-a", *blob);
  ASSERT_TRUE(static_cast<bool>(opened)) << opened.error().message;
  EXPECT_EQ(*opened, secrets);

  EXPECT_FALSE(static_cast<bool>(ConfigSecretsStore::Open(Dek(2), "profile-a", *blob))) << "other DEK";
  EXPECT_FALSE(static_cast<bool>(ConfigSecretsStore::Open(Dek(1), "profile-b", *blob))) << "other profile";
}

class ConfigSecretsStoreFileTest : public ::testing::Test {
protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() /
           ("pp_config_secrets_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
    std::filesystem::remove_all(dir_);
    std::filesystem::create_directories(dir_);
    auto initialized = engine_.Initialize(dir_.string());
    ASSERT_TRUE(static_cast<bool>(initialized)) << initialized.error().message;
  }
  void TearDown() override {
    engine_.Shutdown();
    std::filesystem::remove_all(dir_);
  }
  std::filesystem::path dir_;
  ProfileSecretsEngine engine_;
};

// Locked: not ready, Load and Store refuse. Unlocked (DEK set): Store writes secrets.enc owner-only, Load
// reads it back, storing nothing removes the file, and the ready callback fires once the DEK arrives.
TEST_F(ConfigSecretsStoreFileTest, StoreLoadAndRemoveUnderTheDek) {
  ConfigSecretsStore store(engine_);
  int ready_calls = 0;
  HeldPosts posts;
  store.SetOnReady([&] { ++ready_calls; }, posts.Poster());
  EXPECT_FALSE(store.Ready());
  EXPECT_FALSE(static_cast<bool>(store.Load()));
  EXPECT_FALSE(static_cast<bool>(store.Store(ConfigSecrets{.llm_api_key = "x"})));

  auto set = store.SetDek(Dek(7));
  ASSERT_TRUE(static_cast<bool>(set)) << set.error().message;
  EXPECT_EQ(ready_calls, 0) << "posted, not run inside SetDek";
  posts.RunAll();
  EXPECT_EQ(ready_calls, 1);
  EXPECT_TRUE(store.Ready());

  auto empty = store.Load();
  ASSERT_TRUE(static_cast<bool>(empty)) << empty.error().message;
  EXPECT_TRUE(empty->Empty()) << "no file yet means no secrets, not an error";

  const ConfigSecrets secrets{.llm_api_key = "sk-typed"};
  auto stored = store.Store(secrets);
  ASSERT_TRUE(static_cast<bool>(stored)) << stored.error().message;
  const std::string path = ConfigSecretsStore::PathFor(dir_.string());
  ASSERT_TRUE(std::filesystem::exists(path));
#if !defined(_WIN32)
  EXPECT_EQ(std::filesystem::status(path).permissions(),
            std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);
#endif
  auto loaded = store.Load();
  ASSERT_TRUE(static_cast<bool>(loaded)) << loaded.error().message;
  EXPECT_EQ(*loaded, secrets);

  ASSERT_TRUE(static_cast<bool>(store.Store(ConfigSecrets{})));
  EXPECT_FALSE(std::filesystem::exists(path)) << "nothing to keep, no file";

  store.ClearDek();
  EXPECT_FALSE(store.Ready());
}

// The ready callback reaches the hub through the config listeners, and the hub calls the engine. SetDek runs inside the
// engine's fan-out, where the engine's lock is held and a call back fails (pp-cpp-core v7.17): so the callback is only
// posted there, and run after the unlock has returned it may call the engine.
TEST_F(ConfigSecretsStoreFileTest, AKeyArrivingRunsTheCallbackOnlyAfterTheUnlock) {
  ConfigSecretsStore store(engine_);
  HeldPosts posts;
  int ready_calls = 0;
  bool dek_read = false;
  store.SetOnReady(
      [&] {
        ++ready_calls;
        dek_read = static_cast<bool>(engine_.UnlockedDek()); // an engine call, as the hub's Apply makes
      },
      posts.Poster());
  engine_.RegisterDekConsumer(&store);

  auto unlocked = engine_.Unlock(SecretText("1234"));
  ASSERT_TRUE(static_cast<bool>(unlocked)) << unlocked.error().message;
  EXPECT_TRUE(store.Ready());
  EXPECT_EQ(ready_calls, 0) << "nothing runs inside the fan-out";
  ASSERT_EQ(posts.tasks.size(), 1u);

  posts.RunAll();
  EXPECT_EQ(ready_calls, 1);
  EXPECT_TRUE(dek_read) << "after the unlock, the engine answers";
  engine_.UnregisterDekConsumer(&store);
}

// The callback may only run through `post` (never inside SetDek): one set without a post would never run, so the
// miswire is logged where it is made, not found at the first unlock.
TEST_F(ConfigSecretsStoreFileTest, ACallbackWithoutAPostIsLoggedAndNeverRunsInsideSetDek) {
  ConfigSecretsStore store(engine_);
  auto& capture = StoreLogCapture::Start();
  int ready_calls = 0;
  store.SetOnReady([&] { ++ready_calls; }, {});
  EXPECT_TRUE(capture.Has("a callback without a post")) << "the miswire is reported";
  ASSERT_TRUE(static_cast<bool>(store.SetDek(Dek(3))));
  EXPECT_EQ(ready_calls, 0) << "still never run inside SetDek";
  EXPECT_TRUE(store.Ready());
}

} // namespace
} // namespace pp::dude::config
