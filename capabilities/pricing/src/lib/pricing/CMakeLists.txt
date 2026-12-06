# Initiation billing (codec, store) and the system-control families billing and payment promises ride
# (projects/pricing/); the payment promise itself is pp-cpp-core's (core/payment).
pp_browser_add_lib_library(pp_lib_pricing
  SOURCES
    InitiationBillingCodec.cpp
    InitiationBillingStore.cpp
    InitiationPricing.cpp
    PaymentPromiseWireCodec.cpp
    PricingControlFamilies.cpp
  PUBLIC_LIBS
    pp_core_payment
    pp_core_people_types
    pp_delivery_common
    pp_core_error
    pp_core_crypto)

pp_add_test_subdirectory(tests)
