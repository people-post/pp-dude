#include "platform/OngoingCallService.h"

#include <utility>
#include "platform/types/Names.h"

namespace pp::dude::platform::OngoingCallService {

void SetOngoingCall(const bool on, const std::string& title) {
  (void)on;
  (void)title;
}

void SetHangUpHandler(std::function<void()> fn) {
  (void)std::move(fn);
}

} // namespace pp::dude::platform::OngoingCallService
