#pragma once
// The names `pp::dude::present` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's
// (core/types/CommonNames.h), and the modules below it. The module carries its own, so it does
// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)
// can replace these directives later.
#include "core/types/CommonNames.h"
#include "platform/types/Names.h"
#include "i18n/types/Names.h"
#include "config/types/Names.h"
#include "storage/types/Names.h"
#include "scan/types/Names.h"
#include "ai/types/Names.h"
#include "product/types/Names.h"
#include "view/types/Names.h"
#include "content/types/Names.h"
#include "delivery/types/Names.h"
#include "pricing/types/Names.h"
#include "conversation/types/Names.h"
#include "account/types/Names.h"
#include "messaging/types/Names.h"
#include "media/types/Names.h"
#include "live/types/Names.h"
#include "calls/types/Names.h"
#include "broadcast/types/Names.h"
#include "social/types/Names.h"

namespace pp::dude::present {
using namespace ::pp::core;
using namespace ::pp::dude::platform;
using namespace ::pp::dude::i18n;
using namespace ::pp::dude::config;
using namespace ::pp::dude::storage;
using namespace ::pp::dude::scan;
using namespace ::pp::dude::ai;
using namespace ::pp::dude::product;
using namespace ::pp::dude::view;
using namespace ::pp::content;
using namespace ::pp::delivery;
using namespace ::pp::pricing;
using namespace ::pp::conversation;
using namespace ::pp::account;
using namespace ::pp::messaging;
using namespace ::pp::media;
using namespace ::pp::live;
using namespace ::pp::calls;
using namespace ::pp::broadcast;
using namespace ::pp::social;
namespace os {
using namespace ::pp::core::os;
using namespace ::pp::dude::platform::os;
} // namespace os
} // namespace pp::dude::present
