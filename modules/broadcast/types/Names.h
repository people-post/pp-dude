#pragma once
// The names `pp::broadcast` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's
// (core/types/CommonNames.h), and the pp-cpp-comms modules below it. The module carries its own, so it does
// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)
// can replace these directives later.
#include "core/types/CommonNames.h"
#include "content/types/Names.h"
#include "delivery/types/Names.h"
#include "media/types/Names.h"
#include "live/types/Names.h"

namespace pp::broadcast {
using namespace ::pp::core;
using namespace ::pp::content;
using namespace ::pp::delivery;
using namespace ::pp::media;
using namespace ::pp::live;
} // namespace pp::broadcast
