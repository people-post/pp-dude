#pragma once
// The names `pp::dude::ai` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's
// (core/types/CommonNames.h), and the modules below it. The module carries its own, so it does
// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)
// can replace these directives later.
#include "core/types/CommonNames.h"
#include "platform/types/Names.h"
#include "i18n/types/Names.h"
#include "config/types/Names.h"
#include "delivery/types/Names.h"
#include "conversation/types/Names.h"
#include "messaging/types/Names.h"

namespace pp::dude::ai {
using namespace ::pp::core;
using namespace ::pp::dude::platform;
using namespace ::pp::dude::i18n;
using namespace ::pp::dude::config;
using namespace ::pp::delivery;
using namespace ::pp::conversation;
using namespace ::pp::messaging;
namespace os {
using namespace ::pp::core::os;
using namespace ::pp::dude::platform::os;
} // namespace os
} // namespace pp::dude::ai
