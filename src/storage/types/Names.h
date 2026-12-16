#pragma once
// The names `pp::dude::storage` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's
// (core/types/CommonNames.h), and the modules below it. The module carries its own, so it does
// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)
// can replace these directives later.
#include "core/types/CommonNames.h"
#include "content/types/Names.h"
#include "delivery/types/Names.h"
#include "conversation/types/Names.h"
#include "messaging/types/Names.h"
#include "calls/types/Names.h"
#include "social/types/Names.h"

namespace pp::dude::storage {
using namespace ::pp::core;
using namespace ::pp::content;
using namespace ::pp::delivery;
using namespace ::pp::conversation;
using namespace ::pp::messaging;
using namespace ::pp::calls;
using namespace ::pp::social;
} // namespace pp::dude::storage
