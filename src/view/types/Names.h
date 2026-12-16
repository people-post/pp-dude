#pragma once
// The names `pp::dude::view` code reads unqualified (transitional): pp-cpp-common's, and no one else's (the
// view's fence, scripts/check/check_view_includes.py). Qualifying them (`common::Value`) can replace this.
namespace pp::common {}

namespace pp::dude::view {
using namespace ::pp::common;
} // namespace pp::dude::view
