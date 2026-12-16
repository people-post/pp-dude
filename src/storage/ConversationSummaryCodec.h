#pragma once

#include "conversation/types/ThreadMemoryTypes.h"

#include "common/Error.h"

#include <optional>
#include <string>
#include "storage/types/Names.h"

namespace pp::dude::storage {

/** JSON codec for thread.db memory key `summary` (D070). */
class ConversationSummaryCodec {
public:
  static constexpr const char* kSummaryKey = "summary";
  static constexpr int kSchemaVersion = 1;

  static Roe<std::string> Encode(const ConversationSummary& summary);
  static Roe<ConversationSummary> Decode(const std::string& json);
};

} // namespace pp::dude::storage
