#include "platform/DesktopLocalNotifier.h"

#include "core/types/Localized.h"
#include "core/runtime/AppLifecycle.h"
#include "common/runtime/AppRuntime.h"
#include "platform/desktop/LocalNotifierImpl.h"
#include "common/Logger.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

DesktopLocalNotifier::DesktopLocalNotifier() {
  redirectLogger("LocalNotifier");
}

void DesktopLocalNotifier::NotifyIncoming(const std::string& title, const std::string& body,
                                          const std::string& thread_id, int /*thread_unread*/) {
  if (AppLifecycle::IsUserAttentive()) {
    return;
  }
  desktop::PostDesktopNotification(title.empty() ? Localized("notification.new_message") : title,
                                   body.empty() ? Localized("notification.new_message_body") : body, thread_id);
}

void DesktopLocalNotifier::ClearForThread(const std::string& thread_id) {
  desktop::ClearDesktopNotification(thread_id);
}

void DesktopLocalNotifier::SetActivationHandler(std::function<void(std::string thread_id)> handler) {
  desktop::SetDesktopNotificationActivationHandler([handler = std::move(handler)](const std::string& thread_id) {
    // Named logger (same node as Module redirect) — safe from watch thread.
    if (!handler) {
      logging::getLogger("LocalNotifier").warning << "Activation ignored: no handler";
      return;
    }
    AppRuntime::PostUI([handler, thread_id]() mutable {
      logging::getLogger("LocalNotifier").info << "Activation on UI thread thread=" << thread_id;
      handler(thread_id);
    });
  });
}

void DesktopLocalNotifier::Shutdown() {
  desktop::ShutdownDesktopNotifications();
}

} // namespace pp::dude::platform
