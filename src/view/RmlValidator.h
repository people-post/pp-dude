#pragma once

#include <string>
#include <vector>
#include "view/types/Names.h"

namespace pp::dude::view {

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

} // namespace pp::dude::view
