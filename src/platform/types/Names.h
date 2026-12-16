#pragma once
// The names `pp::dude::platform` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's
// (core/types/CommonNames.h), and the modules below it. The module carries its own, so it does
// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)
// can replace these directives later.
#include "core/types/CommonNames.h"

namespace pp::dude::platform {
using namespace ::pp::core;
namespace os {
using namespace ::pp::core::os;
} // namespace os
} // namespace pp::dude::platform
