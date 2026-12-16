#include "present/settings/ReachabilityNudge.h"
#include "present/types/Names.h"

namespace pp::dude::present {

int ReachabilityNudgeSeverity(const std::string& status_key) {
  if (status_key == kReachabilityNudgeOutboundOnly) {
    return 1;
  }
  if (status_key == kReachabilityNudgeBlocked) {
    return 2;
  }
  return 0;
}

} // namespace pp::dude::present
