// "Add contact" by name or ID asks the directory off the UI thread and the answer comes back to the controller. When
// the controller is gone by then (a test's, a teardown's) the answer is dropped: it used to go through the static
// Instance() to a controller that no longer existed.
#include "common/runtime/AppRuntime.h"
#include "view/UserFeedback.h"
#include "present/contacts/ContactsController.h"
#include "i18n/LocalizationService.h"
#include "core/directory/DirectoryWords.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace pbr {
namespace {

TEST(ContactsAddByQueryTest, ADirectoryAnswerAfterTheControllerWasDestroyedIsDropped) {
  AppRuntime::Initialize(AppRuntimeConfig{});
  ASSERT_TRUE(LocalizationService::Instance().LoadFromAssets(PP_BROWSER_ASSETS_DIR));
  LocalizationService::Instance().SetPreferredLanguage("en");
  std::vector<std::string> toasts;
  ShellFeedbackPorts feedback;
  feedback.show_toast = [&toasts](const std::string& message, ToastDuration) { toasts.push_back(message); };
  UserFeedback::BindPorts(feedback);
  std::atomic<bool> searched{false};
  ContactsController next; // a later controller is the installed one by the time the answer comes
  {
    auto controller = std::make_unique<ContactsController>();
    ContactsController::InstallInstance(*controller);
    MessagingContactsPorts ports;
    ports.search_people = [&searched](const std::string&) -> Roe<std::vector<pp::core::DirectoryHit>> {
      searched = true;
      return std::vector<pp::core::DirectoryHit>{}; // "no such person": a toast when it is heard
    };
    controller->BindContactsPorts(ports);
    controller->AddContactByQuery("ada");
    // The worker answers; its reply waits in the UI queue, which only this thread runs.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!searched && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(searched);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    controller->BindContactsPorts({});
    ContactsController::InstallInstance(next);
  }
  AppRuntime::DrainWorkersThenUI();
  AppRuntime::RunUITasks();
  EXPECT_TRUE(toasts.empty()) << "the destroyed controller's answer was not delivered to anyone";

  // A controller that is alive still hears its own answer.
  ContactsController::InstallInstance(next);
  MessagingContactsPorts live_ports;
  live_ports.search_people = [](const std::string&) -> Roe<std::vector<pp::core::DirectoryHit>> {
    return std::vector<pp::core::DirectoryHit>{};
  };
  next.BindContactsPorts(live_ports);
  next.AddContactByQuery("bob");
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (toasts.empty() && std::chrono::steady_clock::now() < deadline) {
    AppRuntime::DrainWorkersThenUI();
    AppRuntime::RunUITasks();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  EXPECT_EQ(toasts.size(), 1u) << "a live controller's answer is delivered";
  next.BindContactsPorts({});
  UserFeedback::BindPorts({});
  ContactsController::ClearInstance();
  AppRuntime::Shutdown();
}

} // namespace
} // namespace pbr
