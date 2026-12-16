#pragma once

#include <string>
#include <vector>
#include "ai/types/Names.h"

namespace pp::dude::ai {

struct ValidationResult {
  bool ok = true;
  std::vector<std::string> errors;
};

class RmlValidator {
public:
  static ValidationResult ValidateRml(const std::string& rml);
  static ValidationResult ValidateFragment(const std::string& rml_fragment);
  static ValidationResult ValidateRcss(const std::string& rcss);
};

} // namespace pp::dude::ai
