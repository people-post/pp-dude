#include "product/UiDemoConfig.h"
#include "product/types/Names.h"

namespace pp::dude::product {

std::string_view ResolveBootstrapPin(const bool ui_demo, const std::string_view given) {
  return ui_demo ? std::string_view(kUiDemoPin) : given;
}

} // namespace pp::dude::product
