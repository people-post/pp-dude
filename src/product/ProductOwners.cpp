#include "product/ProductOwners.h"
#include "product/types/Names.h"

namespace pp::dude::product {

std::vector<pp::OwnerThreadSpec> ProductOwnerThreads() {
  return {MediaSessionsOwnerThread()};
}

AppRuntimeConfig ProductRuntimeConfig() {
  AppRuntimeConfig config;
  config.owners = ProductOwnerThreads();
  return config;
}

AppRuntimeConfig ManualOwnerRuntimeConfig() {
  return pp::ManualOwnerRuntimeConfig(ProductOwnerThreads());
}

} // namespace pp::dude::product
