#include "platform/ui/TrayIcon.h"

#include <gtest/gtest.h>

#include <memory>
#include "platform/types/Names.h"

namespace pp::dude::platform {
namespace {

struct FakeTrayState {
  bool can_create = true;
  int creates = 0;
  int destroys = 0;
  bool alive = false;
  TrayMenuSpec spec;
};

class FakeTrayBackend final : public ITrayBackend {
public:
  explicit FakeTrayBackend(FakeTrayState& state) : state_(state) {}
  bool Create(const TrayMenuSpec& spec) override {
    ++state_.creates;
    state_.alive = state_.can_create;
    if (state_.alive) {
      state_.spec = spec;
    }
    return state_.alive;
  }
  void Destroy() override {
    ++state_.destroys;
    state_.alive = false;
  }

private:
  FakeTrayState& state_;
};

TEST(TrayIconTest, NoTrayIsNotAnErrorAndStaysUnavailable) {
  FakeTrayState state;
  state.can_create = false;
  TrayIcon tray(std::make_unique<FakeTrayBackend>(state));
  EXPECT_FALSE(tray.Start({}));
  EXPECT_FALSE(tray.Available());
  tray.Stop();
  EXPECT_EQ(state.destroys, 0) << "nothing was created, nothing is destroyed";
}

TEST(TrayIconTest, AMissingBackendBehavesLikeNoTray) {
  TrayIcon tray(nullptr);
  EXPECT_FALSE(tray.Start({}));
  EXPECT_FALSE(tray.Available());
}

TEST(TrayIconTest, StartIsIdempotentAndHandsTheMenuToTheBackend) {
  FakeTrayState state;
  TrayIcon tray(std::make_unique<FakeTrayBackend>(state));
  int shown = 0;
  int quit = 0;
  TrayMenuSpec spec;
  spec.show_label = "Show window";
  spec.quit_label = "Quit";
  spec.on_show = [&shown]() { ++shown; };
  spec.on_quit = [&quit]() { ++quit; };
  EXPECT_TRUE(tray.Start(spec));
  EXPECT_TRUE(tray.Start(spec));
  EXPECT_EQ(state.creates, 1);
  EXPECT_TRUE(tray.Available());
  EXPECT_EQ(state.spec.show_label, "Show window");
  state.spec.on_show();
  state.spec.on_quit();
  EXPECT_EQ(shown, 1);
  EXPECT_EQ(quit, 1);
}

TEST(TrayIconTest, StopAndDestructionTakeTheTrayDownOnce) {
  FakeTrayState state;
  {
    TrayIcon tray(std::make_unique<FakeTrayBackend>(state));
    ASSERT_TRUE(tray.Start({}));
    tray.Stop();
    EXPECT_FALSE(tray.Available());
    EXPECT_EQ(state.destroys, 1);
    EXPECT_TRUE(tray.Start({})) << "a stopped tray can be started again";
  }
  EXPECT_EQ(state.destroys, 2);
  EXPECT_FALSE(state.alive);
}

} // namespace
} // namespace pp::dude::platform
