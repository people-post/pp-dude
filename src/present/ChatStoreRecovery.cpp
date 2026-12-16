#include "present/ChatStoreRecovery.h"
#include "view/ViewSystem.h"

#include "view/UserFeedback.h"

#include <utility>
#include "present/types/Names.h"

namespace pp::dude::present {

std::optional<ChatStoreRecoveryPrompt> ChatStoreRecoveryFor(const std::optional<ChatStoreProblem>& problem) {
  if (!problem) {
    return std::nullopt;
  }
  ChatStoreRecoveryPrompt prompt;
  if (*problem == ChatStoreProblem::Newer) {
    prompt.title_key = "chats.recovery.newer_title";
    prompt.message_key = "chats.recovery.newer_message";
  } else {
    prompt.title_key = "chats.recovery.not_upgraded_title";
    prompt.message_key = "chats.recovery.not_upgraded_message";
  }
  return prompt;
}

void ShowChatStoreRecovery(const ChatStoreRecoveryPrompt& prompt, std::function<void()> reset_chats,
                           std::function<void()> on_declined) {
  UserFeedback::Confirm(
      ViewText(prompt.title_key), ViewText(prompt.message_key),
      [reset_chats = std::move(reset_chats), on_declined = std::move(on_declined)](const bool reset) mutable {
        if (!reset) {
          if (on_declined) {
            on_declined();
          }
          return;
        }
        UserFeedback::ConfirmDestructive(
            ViewText("settings.storage.reset_chats_confirm_title"),
            ViewText("settings.storage.reset_chats_confirm_message"),
            [reset_chats = std::move(reset_chats), on_declined = std::move(on_declined)](const bool confirmed) {
              if (confirmed) {
                if (reset_chats) {
                  reset_chats();
                }
              } else if (on_declined) {
                on_declined();
              }
            },
            ViewText("settings.storage.reset_chats_confirm_ok"));
      },
      ViewText(prompt.action_key));
}

} // namespace pp::dude::present
