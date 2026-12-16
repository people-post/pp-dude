#pragma once

#include "core/types/SecureBlobStore.h"
#include "platform/types/Names.h"

namespace pp::dude::platform {

/** The OS's uninstall-surviving store (`os::SecureBlob*`: the iOS Keychain; unsupported elsewhere). */
ISecureBlobStore& OsSecureBlobStore();

} // namespace pp::dude::platform
